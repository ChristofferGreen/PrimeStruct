#pragma once

// The memory report of a snapshot run (PRIMESTRUCT_UI_MEMORY_REPORT=<path>, docs/roadmap/todo_log.md, the editor-memory
// notes): the app's own physical footprint, the footprint of the web content process behind each markdown preview,
// the footprint each launch phase added, and the memory regions the app holds by tag. Nothing here runs outside a
// snapshot run that asked for it: `memoryReportBegin` is the only entry that switches it on, every other call checks
// one flag and returns.

#import <AppKit/AppKit.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace primec::ui::appkit {

// One reading of the footprints.
struct MemorySample {
  std::string label;
  uint64_t appFootprint = 0;     // phys_footprint of this process (task_info, TASK_VM_INFO)
  uint64_t appPeakFootprint = 0; // the peak of that ledger so far
  uint64_t mallocInUse = 0;      // bytes in live malloc blocks (all zones)
  uint64_t appGraphics =
      0; // the part of the footprint the ledger tags as graphics (IOSurface, GPU buffers)
  uint64_t mallocAllocated = 0;  // bytes the malloc zones hold from the system
  struct Web {
    int32_t pid = 0;        // 0 when WebKit gave no process id
    uint64_t footprint = 0; // ri_phys_footprint of that process, 0 when it could not be read
    bool read = false;
  };
  std::vector<Web> webs;
};

// The app's own phys_footprint in bytes (0 when the call fails).
uint64_t appPhysFootprint();

// The part of the footprint the ledger tags as graphics (compositor surfaces, IOSurface), 0 when the call fails.
uint64_t appGraphicsFootprint();

// The web content process of a WKWebView: its process id through WebKit's `_webProcessIdentifier` (0 when the view
// does not answer it) and its `ri_phys_footprint` from `proc_pid_rusage`.
MemorySample::Web webProcessFootprint(NSView *web);

// Switches the report on for this run: `path` is where it is written, `refreshSteps` the cumulative refresh counts to
// sample after (for example 1, 50, 200).
void memoryReportBegin(const std::string &path, std::vector<int> refreshSteps);
bool memoryReportEnabled();

// The footprint a section of the launch added: the sum over every call that used this label.
class MemoryPhase {
public:
  explicit MemoryPhase(const char *label);
  ~MemoryPhase();
  MemoryPhase(const MemoryPhase &) = delete;
  MemoryPhase &operator=(const MemoryPhase &) = delete;

private:
  const char *label_;
  uint64_t before_;
};

// Takes a sample with the given label (the web views are the open previews' pages).
void memoryReportSample(const std::string &label, const std::vector<NSView *> &webs);

// The same, once per label (a later call with a label already sampled does nothing).
void memoryReportSampleOnce(const char *label);

// Drives the scripted refreshes from the snapshot loop. Called when the app is idle and no page is loading: the first
// call takes the "loaded" sample, each later call refreshes once (the loop waits for the page between calls) and
// samples at the requested counts. Returns true while it has more to do.
bool memoryReportAdvance(const std::vector<NSView *> &webs, const std::function<void()> &refresh);

// Writes the report file (the last sample's `app_footprint` and `web_footprint` first, then everything else).
void memoryReportWrite();

} // namespace primec::ui::appkit
