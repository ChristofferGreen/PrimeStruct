#pragma once

// The folder watch of the AppKit backend (ps_ui_folder_watch, runtime/ui/include/primec/ui/NativeUi.h): one FSEvents stream per
// watched folder, reporting the items created, changed or deleted under it. Nothing here runs until a program asks for
// a watch, and the backend creates no FolderWatcher before then.

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace primec::ui::appkit {

// What happened to one item; the numbers are the PS_UI_FOLDER_* values of the ABI.
enum class FolderChangeKind : int32_t { Created = 1, Changed = 2, Deleted = 3 };

// Called on the main thread, from the main run loop, with the item's path (under the root as it was given to `start`).
using FolderChangeSink = std::function<void(FolderChangeKind kind, const std::string &path)>;

// Watches one folder. Create it, `start` it, and destroy or `stop` it on the main thread.
class FolderWatcher {
public:
  FolderWatcher();
  ~FolderWatcher();
  FolderWatcher(const FolderWatcher &) = delete;
  FolderWatcher &operator=(const FolderWatcher &) = delete;

  // Starts watching `root`; false when it is not an existing folder or the stream cannot start. Changes then reach
  // `sink` from the main run loop, a few tens of milliseconds after they happen (a burst of writes to one item may
  // come as one event).
  bool start(const std::string &root, FolderChangeSink sink);
  // Stops the stream; events that were queued are dropped.
  void stop();

  // The stream and what it reports (an implementation detail; public for the stream's callback).
  struct Impl;

private:
  std::unique_ptr<Impl> impl_;
};

// How FSEvents flags and the state of the disk decide an item's kind. `known` says whether the watch has reported the
// item before (and it was not deleted since); `exists` whether it is on disk now; `isDirectory` whether it is a folder.
// Returns false for an event that is no change of the item (a folder whose contents changed, or a change of only
// permissions or extended attributes of an item the watch knew). Public so a test can check the rules without a disk.
bool classifyFolderEvent(
    uint32_t flags, bool known, bool exists, bool isDirectory, FolderChangeKind &kind);

} // namespace primec::ui::appkit
