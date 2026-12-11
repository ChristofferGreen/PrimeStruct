// The AppKit folder watch (ps_ui_folder_watch, TODO-6334), run against the real backend with no window: the program
// starts the app (the driver sets PRIMESTRUCT_UI_SNAPSHOT, so the app is never active and shows nothing), watches a
// scratch folder, changes files in it and waits for the events with ps_ui_wait_event. Nothing waits for a time: each
// step ends when its events have arrived, and a probe that stops getting events is ended by the test watchdog
// (docs/guides/TestWatchdog.md; every wait beats first).
//
//   PRIMESTRUCT_FOLDER_WATCH_PROBE_DIR=<scratch folder> native_ui_folder_watch_probe
//
// Exit code 0 when every step passed; otherwise the failed step goes to stderr and the code is 1.

#include "primec/support/ProgressBeat.h"
#include "primec/ui/NativeUi.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>

namespace {

namespace fs = std::filesystem;

using Expected = std::set<std::pair<std::string, int32_t>>;

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::fprintf(stderr, "folder watch probe: FAILED: %s\n", what.c_str());
    ++failures;
  }
}

void writeFile(const fs::path &path, const std::string &text, bool append) {
  std::ofstream out(path, append ? std::ios::app : std::ios::trunc);
  out << text;
}

// Waits for events of `watch` until every (path, kind) of `expected` has arrived. Events of other items, and the
// repeated events of a burst, are ignored. No event of the watch `forbidden` (a stopped one) may arrive.
bool waitFor(uint64_t watch, Expected expected, const std::string &step, uint64_t forbidden = 0) {
  while (!expected.empty()) {
    primec::emitProgressBeat("native_ui_folder_watch_probe: waiting for " + step);
    const int32_t kind = ps_ui_wait_event();
    if (kind != PS_UI_EVENT_FOLDER_CHANGED) {
      check(false, step + ": an event of kind " + std::to_string(kind) + " arrived");
      return false;
    }
    check(forbidden == 0 || ps_ui_event_widget() != forbidden,
          step + ": an event of the stopped watch arrived");
    if (ps_ui_event_widget() != watch) {
      continue;
    }
    expected.erase(Expected::value_type(ps_ui_event_text(), ps_ui_event_folder_change()));
  }
  return true;
}

} // namespace

int main(int argc, char **) {
  // The folder comes from the environment: AppKit takes a path argument for a file to open (an open-file event).
  const char *scratch = std::getenv("PRIMESTRUCT_FOLDER_WATCH_PROBE_DIR");
  if (argc != 1 || scratch == nullptr || *scratch == '\0') {
    std::fprintf(stderr,
                 "usage: PRIMESTRUCT_FOLDER_WATCH_PROBE_DIR=<scratch folder> "
                 "native_ui_folder_watch_probe\n");
    return 2;
  }
  std::error_code error;
  const fs::path root = fs::weakly_canonical(scratch, error);
  fs::remove_all(root, error);
  fs::create_directories(root);
  writeFile(root / "existing.txt", "before\n", false);

  check(ps_ui_init("FolderWatchProbe"), "ps_ui_init");
  check(ps_ui_supports(PS_UI_FEATURE_FOLDER_WATCH), "the backend supports the folder watch");
  check(ps_ui_folder_watch("") == 0, "an empty path is not watched");
  check(ps_ui_folder_watch((root / "missing").c_str()) == 0, "a missing folder is not watched");
  check(ps_ui_folder_watch((root / "existing.txt").c_str()) == 0, "a file is not watched");
  check(!ps_ui_folder_unwatch(12345), "a bad watch cannot be stopped");
  check(ps_ui_event_folder_change() == 0, "no folder change before an event");

  const std::string rootText = root.string();
  const uint64_t watch = ps_ui_folder_watch(rootText.c_str());
  check(watch != 0, "the scratch folder is watched");
  if (watch == 0) {
    return 1;
  }

  // A change of a file that was there before: the watch has not seen it, so created and changed both fit.
  writeFile(root / "existing.txt", "after\n", true);
  {
    bool seen = false;
    while (!seen) {
      primec::emitProgressBeat(
          "native_ui_folder_watch_probe: waiting for the change of existing.txt");
      const int32_t kind = ps_ui_wait_event();
      if (kind != PS_UI_EVENT_FOLDER_CHANGED) {
        check(false, "an event of kind " + std::to_string(kind) + " arrived");
        return 1;
      }
      seen = ps_ui_event_widget() == watch &&
             ps_ui_event_text() == (root / "existing.txt").string() &&
             ps_ui_event_folder_change() != PS_UI_FOLDER_DELETED;
    }
  }

  // A new file is created, then changed (the watch has seen it by then), renamed (a deletion and a creation) and
  // removed; a new folder holds a new file.
  writeFile(root / "new.txt", "one\n", false);
  waitFor(watch, {{(root / "new.txt").string(), PS_UI_FOLDER_CREATED}}, "the creation of new.txt");
  writeFile(root / "new.txt", "two\n", true);
  waitFor(watch, {{(root / "new.txt").string(), PS_UI_FOLDER_CHANGED}}, "the change of new.txt");
  fs::rename(root / "new.txt", root / "renamed.txt");
  waitFor(watch,
          {{(root / "new.txt").string(), PS_UI_FOLDER_DELETED},
           {(root / "renamed.txt").string(), PS_UI_FOLDER_CREATED}},
          "the rename of new.txt");
  fs::remove(root / "renamed.txt");
  waitFor(watch,
          {{(root / "renamed.txt").string(), PS_UI_FOLDER_DELETED}},
          "the removal of renamed.txt");
  fs::create_directory(root / "sub");
  waitFor(watch, {{(root / "sub").string(), PS_UI_FOLDER_CREATED}}, "the creation of sub");
  writeFile(root / "sub" / "inner.txt", "inner\n", false);
  waitFor(watch,
          {{(root / "sub" / "inner.txt").string(), PS_UI_FOLDER_CREATED}},
          "the creation of sub/inner.txt");

  // The paths start with the path as it was given: a second watch through a link to the folder.
  const fs::path link = root.parent_path() / (root.filename().string() + "_link");
  fs::remove(link, error);
  fs::create_directory_symlink(root, link);
  const std::string linkText = link.string();
  const uint64_t through = ps_ui_folder_watch(linkText.c_str());
  check(through != 0 && through != watch, "a second watch of the same folder, through a link");
  if (through == 0) {
    return 1;
  }

  // Stopping a watch ends its events: the stopped one must not report the file that the other one does.
  check(ps_ui_folder_unwatch(watch), "the first watch stops");
  check(!ps_ui_folder_unwatch(watch), "a stopped watch cannot be stopped again");
  writeFile(root / "after.txt", "after\n", false);
  waitFor(through,
          {{(link / "after.txt").string(), PS_UI_FOLDER_CREATED}},
          "the creation of after.txt through the link",
          watch);

  check(ps_ui_folder_unwatch(through), "the second watch stops");
  ps_ui_quit();
  fs::remove(link, error);
  fs::remove_all(root, error);
  if (failures != 0) {
    return 1;
  }
  std::puts("native ui folder watch: ok");
  return 0;
}
