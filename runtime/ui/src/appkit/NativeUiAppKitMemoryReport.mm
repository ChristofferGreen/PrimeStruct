#import "NativeUiAppKitMemoryReport.h"

#import <objc/message.h>

#include <libproc.h>
#include <malloc/malloc.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/vm_statistics.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <map>

namespace primec::ui::appkit {
namespace {

struct RegionTotals {
  uint64_t dirty = 0;
  uint64_t swapped = 0;
  uint64_t resident = 0;
  uint64_t count = 0;
};

struct Report {
  bool enabled = false;
  std::string path;
  std::vector<int> steps;
  size_t nextStep = 0;
  int refreshes = 0;
  bool loadedSampled = false;
  uint64_t lastGraphics = 0; // the graphics footprint at the last call of memoryReportAdvance
  int graphicsSteady = 0;    // the calls in a row that read the same graphics footprint
  int graphicsWaits = 0;     // the calls that waited for it to settle
  std::vector<MemorySample> samples;
  std::vector<std::map<uint32_t, RegionTotals>> sampleRegions; // parallel to samples
  std::vector<std::string> phaseOrder;
  std::map<std::string, int64_t> phaseDelta;
  std::map<std::string, int64_t> phaseCalls;
};

Report &report() {
  static Report instance;
  return instance;
}

const char *tagName(uint32_t tag) {
  switch (tag) {
  case 0: return "UNTAGGED";
  case VM_MEMORY_MALLOC: return "MALLOC";
  case VM_MEMORY_MALLOC_SMALL: return "MALLOC_SMALL";
  case VM_MEMORY_MALLOC_LARGE: return "MALLOC_LARGE";
  case VM_MEMORY_MALLOC_TINY: return "MALLOC_TINY";
  case VM_MEMORY_MALLOC_NANO: return "MALLOC_NANO";
  case VM_MEMORY_MALLOC_LARGE_REUSABLE: return "MALLOC_LARGE_REUSABLE";
  case VM_MEMORY_MALLOC_LARGE_REUSED: return "MALLOC_LARGE_REUSED";
  case VM_MEMORY_MALLOC_HUGE: return "MALLOC_HUGE";
  case VM_MEMORY_STACK: return "STACK";
  case VM_MEMORY_DYLIB: return "DYLIB";
  case VM_MEMORY_DYLD: return "DYLD";
  case VM_MEMORY_IOSURFACE: return "IOSURFACE";
  case VM_MEMORY_COREGRAPHICS: return "COREGRAPHICS";
  case VM_MEMORY_COREGRAPHICS_DATA: return "COREGRAPHICS_DATA";
  case VM_MEMORY_COREGRAPHICS_SHARED: return "COREGRAPHICS_SHARED";
  case VM_MEMORY_COREGRAPHICS_BACKINGSTORES: return "COREGRAPHICS_BACKINGSTORES";
  case VM_MEMORY_CGIMAGE: return "CGIMAGE";
  case VM_MEMORY_IMAGEIO: return "IMAGEIO";
  case VM_MEMORY_FOUNDATION: return "FOUNDATION";
  case VM_MEMORY_APPKIT: return "APPKIT";
  case VM_MEMORY_OBJC_DISPATCHERS: return "OBJC_DISPATCHERS";
  case VM_MEMORY_SHARED_PMAP: return "SHARED_PMAP";
  case VM_MEMORY_UNSHARED_PMAP: return "UNSHARED_PMAP";
  case VM_MEMORY_LIBDISPATCH: return "LIBDISPATCH";
  case VM_MEMORY_OS_ALLOC_ONCE: return "OS_ALLOC_ONCE";
  case VM_MEMORY_COREUI: return "COREUI";
  case VM_MEMORY_CORESERVICES: return "CORESERVICES";
  case VM_MEMORY_ATS: return "ATS";
  case VM_MEMORY_LAYERKIT: return "LAYERKIT";
  default: return nullptr;
  }
}

// What the app holds in its address space, summed by VM tag: private dirty and swapped pages (what the footprint
// counts) and resident pages.
std::map<uint32_t, RegionTotals> regionTotals() {
  std::map<uint32_t, RegionTotals> totals;
  mach_vm_address_t address = 0;
  natural_t depth = 0;
  for (;;) {
    mach_vm_size_t size = 0;
    vm_region_submap_info_data_64_t info;
    mach_msg_type_number_t count = VM_REGION_SUBMAP_INFO_COUNT_64;
    if (mach_vm_region_recurse(mach_task_self(), &address, &size, &depth,
                               reinterpret_cast<vm_region_recurse_info_t>(&info), &count) != KERN_SUCCESS) {
      break;
    }
    if (info.is_submap) {
      ++depth;
      continue;
    }
    RegionTotals &entry = totals[info.user_tag];
    entry.dirty += static_cast<uint64_t>(info.pages_dirtied) * vm_page_size;
    entry.swapped += static_cast<uint64_t>(info.pages_swapped_out) * vm_page_size;
    entry.resident += static_cast<uint64_t>(info.pages_resident) * vm_page_size;
    ++entry.count;
    address += size;
  }
  return totals;
}

void appendLine(std::string &out, const char *format, ...) __attribute__((format(printf, 2, 3)));
void appendLine(std::string &out, const char *format, ...) {
  char buffer[512];
  va_list args;
  va_start(args, format);
  std::vsnprintf(buffer, sizeof buffer, format, args);
  va_end(args);
  out += buffer;
}

// A sample taken while the picture is made or after it (the readings of `captureSnapshot` and `finishMemoryReport`).
bool isPictureSample(const std::string &label) {
  return label == "after_picture" || label == "before_capture" || label == "after_capture" || label.rfind("capture_", 0) == 0;
}

unsigned long long wide(uint64_t value) { return static_cast<unsigned long long>(value); }

} // namespace

uint64_t appGraphicsFootprint() {
  task_vm_info_data_t info;
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS) {
    return 0;
  }
  return static_cast<uint64_t>(info.ledger_tag_graphics_footprint + info.ledger_tag_graphics_footprint_compressed);
}

uint64_t appPhysFootprint() {
  task_vm_info_data_t info;
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS) {
    return 0;
  }
  return info.phys_footprint;
}

MemorySample::Web webProcessFootprint(NSView *web) {
  MemorySample::Web result;
  if (web == nil) {
    return result;
  }
  // WebKit's private process id of the page's web content process; asked only when the view answers it.
  const SEL selector = NSSelectorFromString(@"_webProcessIdentifier");
  if (![web respondsToSelector:selector]) {
    return result;
  }
  result.pid = ((int (*)(id, SEL))objc_msgSend)(web, selector);
  if (result.pid <= 0) {
    return result;
  }
  rusage_info_v4 usage{};
  if (proc_pid_rusage(result.pid, RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&usage)) == 0) {
    result.footprint = usage.ri_phys_footprint;
    result.read = true;
  }
  return result;
}

void memoryReportBegin(const std::string &path, std::vector<int> refreshSteps) {
  Report &r = report();
  r.enabled = true;
  r.path = path;
  std::sort(refreshSteps.begin(), refreshSteps.end());
  r.steps = std::move(refreshSteps);
  memoryReportSample("launch_start", {});
}

bool memoryReportEnabled() { return report().enabled; }

MemoryPhase::MemoryPhase(const char *label) : label_(label), before_(0) {
  if (report().enabled) {
    before_ = appPhysFootprint();
  }
}

MemoryPhase::~MemoryPhase() {
  Report &r = report();
  if (!r.enabled) {
    return;
  }
  const std::string name = label_;
  if (r.phaseDelta.find(name) == r.phaseDelta.end()) {
    r.phaseOrder.push_back(name);
  }
  r.phaseDelta[name] += static_cast<int64_t>(appPhysFootprint()) - static_cast<int64_t>(before_);
  r.phaseCalls[name] += 1;
}

void memoryReportSample(const std::string &label, const std::vector<NSView *> &webs) {
  Report &r = report();
  if (!r.enabled) {
    return;
  }
  MemorySample sample;
  sample.label = label;
  task_vm_info_data_t info;
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
    sample.appFootprint = info.phys_footprint;
    sample.appPeakFootprint = info.ledger_phys_footprint_peak;
    sample.appGraphics = static_cast<uint64_t>(info.ledger_tag_graphics_footprint + info.ledger_tag_graphics_footprint_compressed);
  }
  malloc_statistics_t stats{};
  malloc_zone_statistics(nullptr, &stats);
  sample.mallocInUse = stats.size_in_use;
  sample.mallocAllocated = stats.size_allocated;
  for (NSView *web : webs) {
    sample.webs.push_back(webProcessFootprint(web));
  }
  r.samples.push_back(std::move(sample));
  r.sampleRegions.push_back(regionTotals());
}

void memoryReportSampleOnce(const char *label) {
  Report &r = report();
  if (!r.enabled) {
    return;
  }
  for (const MemorySample &sample : r.samples) {
    if (sample.label == label) {
      return;
    }
  }
  memoryReportSample(label, {});
}

bool memoryReportAdvance(const std::vector<NSView *> &webs, const std::function<void()> &refresh) {
  Report &r = report();
  if (!r.enabled) {
    return false;
  }
  if (!r.loadedSampled) {
    // The web view holds about 100 MB of compositor surfaces while its first page loads and gives them back a few turns
    // after the load ends; the "loaded" sample waits until the graphics footprint has stood still for a while (and for
    // at most MaxGraphicsWaits turns), so it does not read the page's transient as the app's own memory.
    constexpr int SteadyCalls = 8;
    constexpr int MaxGraphicsWaits = 400;
    const uint64_t graphics = appGraphicsFootprint();
    r.graphicsSteady = graphics == r.lastGraphics ? r.graphicsSteady + 1 : 0;
    r.lastGraphics = graphics;
    if (r.graphicsSteady < SteadyCalls && r.graphicsWaits++ < MaxGraphicsWaits) {
      return true;
    }
    r.loadedSampled = true;
    memoryReportSample("loaded", webs);
  } else if (r.nextStep < r.steps.size() && r.refreshes == r.steps[r.nextStep]) {
    memoryReportSample("refreshes_" + std::to_string(r.refreshes), webs);
    ++r.nextStep;
  }
  if (r.nextStep >= r.steps.size() || webs.empty()) {
    return false;
  }
  refresh();
  ++r.refreshes;
  return true;
}

void memoryReportWrite() {
  Report &r = report();
  if (!r.enabled || r.samples.empty()) {
    return;
  }
  // The headline is the last reading before the picture; the reading after it only shows what the picture cost.
  size_t headline = r.samples.size() - 1;
  while (headline > 0 && isPictureSample(r.samples[headline].label)) {
    --headline;
  }
  const MemorySample &last = r.samples[headline];
  std::string out;
  appendLine(out, "app_footprint=%llu\n", wide(last.appFootprint));
  if (!last.webs.empty() && last.webs.front().read) {
    appendLine(out, "web_footprint=%llu\n", wide(last.webs.front().footprint));
  } else {
    out += "web_footprint=none\n";
  }
  for (const MemorySample &sample : r.samples) {
    const char *name = sample.label.c_str();
    appendLine(out, "sample.%s.app=%llu\n", name, wide(sample.appFootprint));
    appendLine(out, "sample.%s.app_peak=%llu\n", name, wide(sample.appPeakFootprint));
    appendLine(out, "sample.%s.graphics=%llu\n", name, wide(sample.appGraphics));
    appendLine(out, "sample.%s.malloc_in_use=%llu\n", name, wide(sample.mallocInUse));
    appendLine(out, "sample.%s.malloc_allocated=%llu\n", name, wide(sample.mallocAllocated));
    for (size_t i = 0; i < sample.webs.size(); ++i) {
      const MemorySample::Web &web = sample.webs[i];
      appendLine(out, "sample.%s.web%zu.pid=%d\n", name, i, web.pid);
      if (web.read) {
        appendLine(out, "sample.%s.web%zu=%llu\n", name, i, wide(web.footprint));
      } else {
        appendLine(out, "sample.%s.web%zu=none\n", name, i);
      }
    }
  }
  for (const std::string &name : r.phaseOrder) {
    appendLine(out, "phase.%s=%lld\nphase.%s.calls=%lld\n", name.c_str(), static_cast<long long>(r.phaseDelta[name]),
               name.c_str(), static_cast<long long>(r.phaseCalls[name]));
  }
  for (size_t i = 0; i < r.samples.size(); ++i) {
    for (const auto &entry : r.sampleRegions[i]) {
      const char *name = tagName(entry.first);
      char fallback[32];
      if (name == nullptr) {
        std::snprintf(fallback, sizeof fallback, "TAG_%u", entry.first);
        name = fallback;
      }
      appendLine(out, "region.%s.%s=%llu\nregion.%s.%s.resident=%llu\n", r.samples[i].label.c_str(), name,
                 wide(entry.second.dirty + entry.second.swapped), r.samples[i].label.c_str(), name,
                 wide(entry.second.resident));
    }
  }
  NSString *text = [NSString stringWithUTF8String:out.c_str()];
  [text writeToFile:[NSString stringWithUTF8String:r.path.c_str()] atomically:YES encoding:NSUTF8StringEncoding error:nil];
}

} // namespace primec::ui::appkit
