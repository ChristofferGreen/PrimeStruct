// The folder watch of the AppKit backend: FSEvents (CoreServices, which AppKit has loaded already) delivers the events
// on the main queue, so the backend's event queue is only touched from the main thread. A stream exists only between
// FolderWatcher::start and stop; the first call of ps_ui_folder_watch is the first use of any of this.

#include "NativeUiAppKitFolderWatch.h"

#import <CoreServices/CoreServices.h>
#import <Foundation/Foundation.h>

#include <set>
#include <sys/stat.h>
#include <utility>

namespace primec::ui::appkit {

namespace {

// The seconds FSEvents may collect events before it delivers them (it delivers the first one of a quiet period at once,
// kFSEventStreamCreateFlagNoDefer).
constexpr CFTimeInterval StreamLatency = 0.05;

constexpr uint32_t ContentFlags =
    kFSEventStreamEventFlagItemCreated | kFSEventStreamEventFlagItemRemoved |
    kFSEventStreamEventFlagItemRenamed | kFSEventStreamEventFlagItemModified;
// The events that make the watch scan again (events were dropped): every item under the folder may have changed.
constexpr uint32_t DroppedFlags = kFSEventStreamEventFlagMustScanSubDirs |
                                  kFSEventStreamEventFlagUserDropped |
                                  kFSEventStreamEventFlagKernelDropped;

// What `path` is on disk now.
void statItem(const std::string &path, bool &exists, bool &isDirectory) {
  struct stat info;
  exists = ::lstat(path.c_str(), &info) == 0;
  isDirectory = exists && S_ISDIR(info.st_mode);
}

// The path under the root as the program gave it: FSEvents reports real paths (/private/var for /var).
std::string rebased(const std::string &path, const std::string &realRoot, const std::string &root) {
  if (path.compare(0, realRoot.size(), realRoot) == 0 &&
      (path.size() == realRoot.size() || path[realRoot.size()] == '/')) {
    return root + path.substr(realRoot.size());
  }
  return path;
}

std::string withoutTrailingSlashes(std::string path) {
  while (path.size() > 1 && path.back() == '/') {
    path.pop_back();
  }
  return path;
}

} // namespace

bool classifyFolderEvent(
    uint32_t flags, bool known, bool exists, bool isDirectory, FolderChangeKind &kind) {
  if ((flags & ContentFlags) == 0) {
    return false; // only permissions, ownership, extended attributes or Finder info
  }
  if (!exists) {
    kind =
        FolderChangeKind::Deleted; // removed, moved away, or created and deleted within one burst
    return true;
  }
  const bool appeared =
      (flags & (kFSEventStreamEventFlagItemCreated | kFSEventStreamEventFlagItemRenamed)) != 0;
  if (isDirectory) {
    if (known || !appeared) {
      return false; // a folder whose contents changed is reported through its items
    }
    kind = FolderChangeKind::Created;
    return true;
  }
  kind = !known && appeared ? FolderChangeKind::Created : FolderChangeKind::Changed;
  return true;
}

struct FolderWatcher::Impl {
  FSEventStreamRef stream = nullptr;
  std::string root;     // as the program gave it
  std::string realRoot; // as FSEvents reports it
  FolderChangeSink sink;
  std::set<std::string> known; // items reported created or changed, and not deleted since

  void handle(size_t count, CFArrayRef paths, const FSEventStreamEventFlags *flags) {
    for (size_t i = 0; i < count && stream != nullptr; ++i) {
      const auto item =
          static_cast<CFStringRef>(CFArrayGetValueAtIndex(paths, static_cast<CFIndex>(i)));
      char buffer[4096];
      if (item == nullptr ||
          !CFStringGetCString(item, buffer, sizeof(buffer), kCFStringEncodingUTF8)) {
        continue;
      }
      const std::string path = rebased(withoutTrailingSlashes(buffer), realRoot, root);
      if ((flags[i] & DroppedFlags) != 0) {
        sink(FolderChangeKind::Changed, path);
        continue;
      }
      bool exists = false;
      bool isDirectory = false;
      statItem(path, exists, isDirectory);
      FolderChangeKind kind = FolderChangeKind::Changed;
      if (!classifyFolderEvent(flags[i], known.count(path) != 0, exists, isDirectory, kind)) {
        continue;
      }
      if (kind == FolderChangeKind::Deleted) {
        known.erase(path);
      } else {
        known.insert(path);
      }
      sink(kind, path);
    }
  }
};

namespace {
void streamCallback(ConstFSEventStreamRef,
                    void *info,
                    size_t count,
                    void *paths,
                    const FSEventStreamEventFlags flags[],
                    const FSEventStreamEventId[]) {
  static_cast<FolderWatcher::Impl *>(info)->handle(count, static_cast<CFArrayRef>(paths), flags);
}
} // namespace

FolderWatcher::FolderWatcher() : impl_(std::make_unique<Impl>()) {
}

FolderWatcher::~FolderWatcher() {
  stop();
}

bool FolderWatcher::start(const std::string &root, FolderChangeSink sink) {
  stop();
  char resolved[4096];
  if (root.empty() || ::realpath(root.c_str(), resolved) == nullptr) {
    return false;
  }
  bool exists = false;
  bool isDirectory = false;
  statItem(resolved, exists, isDirectory);
  if (!isDirectory) {
    return false;
  }
  impl_->root = withoutTrailingSlashes(root);
  impl_->realRoot = withoutTrailingSlashes(resolved);
  impl_->sink = std::move(sink);
  impl_->known.clear();
  @autoreleasepool {
    NSArray *roots = @[ [NSString stringWithUTF8String:resolved] ];
    FSEventStreamContext context{0, impl_.get(), nullptr, nullptr, nullptr};
    impl_->stream = FSEventStreamCreate(kCFAllocatorDefault,
                                        &streamCallback,
                                        &context,
                                        (__bridge CFArrayRef)roots,
                                        kFSEventStreamEventIdSinceNow,
                                        StreamLatency,
                                        kFSEventStreamCreateFlagFileEvents |
                                            kFSEventStreamCreateFlagUseCFTypes |
                                            kFSEventStreamCreateFlagNoDefer);
  }
  if (impl_->stream == nullptr) {
    return false;
  }
  FSEventStreamSetDispatchQueue(impl_->stream, dispatch_get_main_queue());
  if (!FSEventStreamStart(impl_->stream)) {
    FSEventStreamInvalidate(impl_->stream);
    FSEventStreamRelease(impl_->stream);
    impl_->stream = nullptr;
    return false;
  }
  return true;
}

void FolderWatcher::stop() {
  if (impl_->stream == nullptr) {
    return;
  }
  FSEventStreamStop(impl_->stream);
  FSEventStreamInvalidate(impl_->stream);
  FSEventStreamRelease(impl_->stream);
  impl_->stream = nullptr;
  impl_->sink = nullptr;
}

} // namespace primec::ui::appkit
