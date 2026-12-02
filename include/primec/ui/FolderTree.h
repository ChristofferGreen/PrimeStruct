#pragma once

// The folder tree every UI backend shares (ps_ui_tree_* in primec/ui/NativeUi.h): what a folder holds, listed one
// level at a time as the user opens folders, and which folders are open. The backends draw it (an NSOutlineView on
// macOS) and answer the user's clicks; this class owns the data, so what the tree shows is the same on every backend.

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace primec::ui {

// One item of a folder.
struct FolderEntry {
  std::string name;
  bool folder = false;
};

// The items of the folder `path` (not "." and "..", and not the .DS_Store files of the Finder), folders first, then by
// name: a case-insensitive comparison of the bytes, ties by the bytes themselves. A link counts as what it points to; a
// link to nothing is a file. False when `path` is not a folder that can be read.
bool listFolder(const std::string &path, std::vector<FolderEntry> &entries);

// True when `path` is a folder (a link to one too).
bool isFolderPath(const std::string &path);

// True when `path` is a file that is not a folder (a link to a file too).
bool isFilePath(const std::string &path);

// A root folder and the folders opened under it. A folder is listed when it is first opened and again when
// `itemChanged` says something in it changed; a folder that was never opened is never read.
class FolderTree {
public:
  struct Node {
    std::string name;
    std::string path; // the root's path as it was given, then "/" and the names down to this item
    bool folder = false;
    bool loaded = false;   // the folder has been listed: `children` is what it held then
    bool expanded = false; // the folder is open (it is loaded then)
    Node *parent = nullptr;
    std::vector<std::unique_ptr<Node>> children;
  };

  // A row of the tree as the user sees it, top down, with the number of folders above it.
  struct Row {
    const Node *node = nullptr;
    int depth = 0;
  };

  // Shows the folder `path` as the root, open, with its items listed; trailing slashes are dropped. "" removes the
  // root. False (and the tree as it was) when `path` is not a folder that can be read.
  bool setRoot(const std::string &path);

  const Node *root() const {
    return root_.get();
  }
  // The item at `path`, which starts with the root's path; nullptr for none (or one not listed yet).
  const Node *find(const std::string &path) const;

  // Opens or closes the folder at `path` (opening lists it first). False for a path that is not a folder of the
  // tree, or a folder that cannot be listed (it stays closed).
  bool setExpanded(const std::string &path, bool expanded);

  // Something at `path` was created, changed or deleted: the folder that holds it is listed again when it is loaded
  // (items that are still there keep their place and whether they are open). Returns that folder, or nullptr when
  // nothing needed listing (a folder nobody opened, a path outside the tree, the root itself).
  const Node *itemChanged(const std::string &path);

  // The rows of the open folders, the root first.
  std::vector<Row> visibleRows() const;

private:
  Node *findNode(const std::string &path) const;
  bool list(Node &folder);
  void forget(Node &node);
  void remember(Node &node);

  std::unique_ptr<Node> root_;
  std::unordered_map<std::string, Node *> index_;
};

} // namespace primec::ui
