// Folder trees on the headless backend (PS_UI_FEATURE_FOLDER_TREE): the tree is the shared FolderTree over the real disk,
// the sidebar a window attribute tests read back, and the user's choices and the disk's changes are scripted actions.

#include "NativeUiHeadlessState.h"

#include "primec/ui/FileStamp.h"
#include "primec/ui/FolderTree.h"
#include "primec/ui/NativeUi.h"
#include "primec/ui/NativeUiHeadless.h"
#include "primec/ui/ProjectEntry.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

using namespace primec::ui::headless::detail;

namespace primec::ui::headless {
void recordScenario(const std::string &entry);
std::string encodeScenarioText(const std::string &text);

namespace {
void push(Action::Kind kind,
          uint64_t handle,
          std::string text,
          int32_t command,
          std::string second = std::string()) {
  Action action;
  action.kind = kind;
  action.handle = handle;
  action.text = std::move(text);
  action.command = command;
  action.second = std::move(second);
  enqueueAction(std::move(action));
}
} // namespace

void pushTreeFile(uint64_t tree, std::string path) {
  recordScenario("treefile:" + std::to_string(tree) + ":" + encodeScenarioText(path));
  push(Action::Kind::TreeFile, tree, std::move(path), 0);
}

void pushTreeExpand(uint64_t tree, std::string path, bool expanded) {
  recordScenario(std::string(expanded ? "treeopen:" : "treeclose:") + std::to_string(tree) + ":" +
                 encodeScenarioText(path));
  push(Action::Kind::TreeExpand, tree, std::move(path), expanded ? 1 : 0);
}

void pushDiskWrite(std::string path, std::string text) {
  recordScenario("diskwrite:" + encodeScenarioText(path) + ":" + encodeScenarioText(text));
  push(Action::Kind::DiskWrite, 0, std::move(path), 0, std::move(text));
}

void pushDiskRemove(std::string path) {
  recordScenario("diskremove:" + encodeScenarioText(path));
  push(Action::Kind::DiskRemove, 0, std::move(path), 0);
}

void pushDiskMakeFolder(std::string path) {
  recordScenario("diskfolder:" + encodeScenarioText(path));
  push(Action::Kind::DiskFolder, 0, std::move(path), 0);
}

std::vector<std::string> treeRows(uint64_t tree) {
  std::vector<std::string> rows;
  const primec::ui::FolderTree *model = folderTree(tree);
  if (model == nullptr) {
    return rows;
  }
  for (const primec::ui::FolderTree::Row &row : model->visibleRows()) {
    rows.push_back(std::string(static_cast<size_t>(row.depth) * 2, ' ') + row.node->name +
                   (row.node->folder ? "/" : ""));
  }
  return rows;
}

} // namespace primec::ui::headless

namespace primec::ui::headless::detail {

void applyDiskAction(const Action &action) {
  namespace fs = std::filesystem;
  std::error_code error;
  switch (action.kind) {
  case Action::Kind::DiskWrite: {
    const bool existed = fs::exists(action.text, error);
    fs::file_time_type before;
    if (existed) {
      before = fs::last_write_time(action.text, error);
    }
    {
      std::ofstream file(action.text, std::ios::binary | std::ios::trunc);
      file << action.second;
    }
    if (existed) {
      fs::last_write_time(action.text, before + std::chrono::seconds(2), error);
    }
    break;
  }
  case Action::Kind::DiskRemove:
    fs::remove_all(action.text, error);
    break;
  case Action::Kind::DiskFolder:
    fs::create_directories(action.text, error);
    break;
  default:
    break;
  }
}

} // namespace primec::ui::headless::detail

extern "C" {

uint64_t ps_ui_tree_create(void) {
  State &s = state();
  if (!usable()) {
    return loggedHandle("ps_ui_tree_create()", 0);
  }
  const uint64_t handle = s.nextHandle++;
  s.trees[handle] = std::make_unique<primec::ui::FolderTree>();
  return loggedHandle("ps_ui_tree_create()", handle);
}

bool ps_ui_tree_set_root(uint64_t tree, const char *path) {
  const std::string call = "ps_ui_tree_set_root(" + std::to_string(tree) + ", " + quote(path) + ")";
  primec::ui::FolderTree *model = usable() ? folderTree(tree) : nullptr;
  return loggedFlag(call, model != nullptr && path != nullptr && model->setRoot(path));
}

bool ps_ui_tree_item_changed(uint64_t tree, const char *path) {
  const std::string call =
      "ps_ui_tree_item_changed(" + std::to_string(tree) + ", " + quote(path) + ")";
  primec::ui::FolderTree *model = usable() ? folderTree(tree) : nullptr;
  return loggedFlag(call,
                    model != nullptr && path != nullptr && model->itemChanged(path) != nullptr);
}

bool ps_ui_tree_set_expanded(uint64_t tree, const char *path, bool expanded) {
  const std::string call = "ps_ui_tree_set_expanded(" + std::to_string(tree) + ", " + quote(path) +
                           ", " + flag(expanded) + ")";
  primec::ui::FolderTree *model = usable() ? folderTree(tree) : nullptr;
  return loggedFlag(call,
                    model != nullptr && path != nullptr && model->setExpanded(path, expanded));
}

bool ps_ui_window_set_sidebar(uint64_t window, uint64_t tree) {
  const std::string call =
      "ps_ui_window_set_sidebar(" + std::to_string(window) + ", " + std::to_string(tree) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  const bool ok = w != nullptr && (tree == 0 || folderTree(tree) != nullptr);
  if (ok) {
    w->state.sidebar = tree;
    if (tree == 0) {
      w->state.developmentArea = false;
      dropWindowDisplay(window);
    }
  }
  return loggedFlag(call, ok);
}

bool ps_ui_window_set_development_area(uint64_t window, bool shown) {
  const std::string call =
      "ps_ui_window_set_development_area(" + std::to_string(window) + ", " + flag(shown) + ")";
  Window *w = usable() ? liveWindow(window) : nullptr;
  const bool ok = w != nullptr && w->state.sidebar != 0;
  if (ok) {
    w->state.developmentArea = shown;
    if (!shown) {
      dropWindowDisplay(window);
    }
  }
  return loggedFlag(call, ok);
}

bool ps_ui_note_step(const char *step) {
  return loggedFlag("ps_ui_note_step(" + quote(step) + ")", step != nullptr);
}

bool ps_ui_path_is_folder(const char *path) {
  const std::string call = "ps_ui_path_is_folder(" + quote(path) + ")";
  return loggedFlag(call, usable() && path != nullptr && primec::ui::isFolderPath(path));
}

bool ps_ui_path_is_file(const char *path) {
  const std::string call = "ps_ui_path_is_file(" + quote(path) + ")";
  return loggedFlag(call, usable() && path != nullptr && primec::ui::isFilePath(path));
}

const char *ps_ui_project_entry(const char *folder) {
  const std::string call = "ps_ui_project_entry(" + quote(folder) + ")";
  State &s = state();
  s.returnedText = usable() && folder != nullptr ? primec::ui::projectEntry(folder) : std::string();
  return logged(call, s.returnedText.c_str(), quote(s.returnedText));
}

const char *ps_ui_read_text(const char *path) {
  const std::string call = "ps_ui_read_text(" + quote(path) + ")";
  State &s = state();
  s.returnedText = usable() && path != nullptr ? primec::ui::readTextFile(path) : std::string();
  return logged(call, s.returnedText.c_str(), quote(s.returnedText));
}

bool ps_ui_write_text(const char *path, const char *text) {
  const std::string call = "ps_ui_write_text(" + quote(path) + ", " + quote(text) + ")";
  return loggedFlag(call,
                    usable() && path != nullptr && text != nullptr &&
                        primec::ui::writeTextFile(path, text));
}

const char *ps_ui_today(void) {
  State &s = state();
  s.returnedText = "2000-01-01";
  return logged("ps_ui_today()", s.returnedText.c_str(), quote(s.returnedText));
}

bool ps_ui_text_view_changed_on_disk(uint64_t view, const char *path) {
  const std::string call =
      "ps_ui_text_view_changed_on_disk(" + std::to_string(view) + ", " + quote(path) + ")";
  const TextView *v = usable() ? textView(view) : nullptr;
  bool changed = false;
  if (v != nullptr && path != nullptr && v->diskPath == path && v->diskStamp.size >= 0) {
    primec::ui::FileStamp now;
    changed = primec::ui::fileStamp(path, now) && !(now == v->diskStamp);
  }
  return loggedFlag(call, changed);
}

} // extern "C"
