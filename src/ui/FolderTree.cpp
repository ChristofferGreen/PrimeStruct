#include "primec/ui/FolderTree.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace primec::ui {

namespace {

namespace fs = std::filesystem;

// The ASCII letters compare as lower case, every other byte as it is.
int foldedByte(char byte) {
  return std::tolower(static_cast<unsigned char>(byte));
}

bool nameBefore(const FolderEntry &a, const FolderEntry &b) {
  if (a.folder != b.folder) {
    return a.folder;
  }
  const size_t common = std::min(a.name.size(), b.name.size());
  for (size_t at = 0; at < common; ++at) {
    const int left = foldedByte(a.name[at]);
    const int right = foldedByte(b.name[at]);
    if (left != right) {
      return left < right;
    }
  }
  if (a.name.size() != b.name.size()) {
    return a.name.size() < b.name.size();
  }
  return a.name < b.name;
}

std::string withoutTrailingSlashes(std::string path) {
  while (path.size() > 1 && path.back() == '/') {
    path.pop_back();
  }
  return path;
}

std::string joinPath(const std::string &folder, const std::string &name) {
  return folder == "/" ? "/" + name : folder + "/" + name;
}

std::string lastComponent(const std::string &path) {
  const size_t slash = path.rfind('/');
  if (path.size() <= 1 || slash == std::string::npos) {
    return path;
  }
  return path.substr(slash + 1);
}

} // namespace

bool isFolderPath(const std::string &path) {
  std::error_code error;
  return !path.empty() && fs::is_directory(path, error);
}

bool isFilePath(const std::string &path) {
  std::error_code error;
  return !path.empty() && fs::exists(path, error) && !fs::is_directory(path, error);
}

bool listFolder(const std::string &path, std::vector<FolderEntry> &entries) {
  entries.clear();
  std::error_code error;
  if (path.empty() || !fs::is_directory(path, error)) {
    return false;
  }
  fs::directory_iterator it(path, error);
  if (error) {
    return false;
  }
  for (const fs::directory_iterator end; it != end; it.increment(error)) {
    if (error) {
      break;
    }
    FolderEntry entry;
    entry.name = it->path().filename().string();
    if (entry.name.empty() || entry.name == ".DS_Store") {
      continue;
    }
    std::error_code kind;
    entry.folder = it->is_directory(kind) && !kind;
    entries.push_back(std::move(entry));
  }
  std::sort(entries.begin(), entries.end(), nameBefore);
  return true;
}

bool FolderTree::setRoot(const std::string &path) {
  if (path.empty()) {
    root_.reset();
    index_.clear();
    return true;
  }
  const std::string clean = withoutTrailingSlashes(path);
  std::vector<FolderEntry> probe;
  if (!listFolder(clean, probe)) {
    return false;
  }
  root_.reset();
  index_.clear();
  root_ = std::make_unique<Node>();
  root_->name = lastComponent(clean);
  root_->path = clean;
  root_->folder = true;
  remember(*root_);
  return setExpanded(clean, true);
}

FolderTree::Node *FolderTree::findNode(const std::string &path) const {
  const auto found = index_.find(withoutTrailingSlashes(path));
  return found != index_.end() ? found->second : nullptr;
}

const FolderTree::Node *FolderTree::find(const std::string &path) const {
  return findNode(path);
}

void FolderTree::remember(Node &node) {
  index_[node.path] = &node;
}

void FolderTree::forget(Node &node) {
  for (const auto &child : node.children) {
    forget(*child);
  }
  index_.erase(node.path);
}

bool FolderTree::list(Node &folder) {
  std::vector<FolderEntry> entries;
  const bool listed = listFolder(folder.path, entries);
  std::vector<std::unique_ptr<Node>> before = std::move(folder.children);
  folder.children.clear();
  if (!listed) {
    for (const auto &gone : before) {
      forget(*gone);
    }
    folder.loaded = false;
    folder.expanded = false;
    return false;
  }
  std::unordered_map<std::string, size_t> kept;
  for (size_t at = 0; at < before.size(); ++at) {
    kept[before[at]->name] = at;
  }
  for (const FolderEntry &entry : entries) {
    const auto old = kept.find(entry.name);
    if (old != kept.end() && before[old->second] != nullptr &&
        before[old->second]->folder == entry.folder) {
      folder.children.push_back(std::move(before[old->second]));
      continue;
    }
    auto node = std::make_unique<Node>();
    node->name = entry.name;
    node->path = joinPath(folder.path, entry.name);
    node->folder = entry.folder;
    node->parent = &folder;
    remember(*node);
    folder.children.push_back(std::move(node));
  }
  for (const auto &gone : before) {
    if (gone != nullptr) {
      forget(*gone);
    }
  }
  folder.loaded = true;
  return true;
}

bool FolderTree::setExpanded(const std::string &path, bool expanded) {
  Node *node = findNode(path);
  if (node == nullptr || !node->folder) {
    return false;
  }
  if (!expanded) {
    node->expanded = false;
    return true;
  }
  if (!node->loaded && !list(*node)) {
    return false;
  }
  node->expanded = true;
  return true;
}

const FolderTree::Node *FolderTree::itemChanged(const std::string &path) {
  const std::string clean = withoutTrailingSlashes(path);
  const size_t slash = clean.rfind('/');
  if (root_ == nullptr || slash == std::string::npos || clean == root_->path) {
    return nullptr;
  }
  Node *parent = findNode(slash == 0 ? "/" : clean.substr(0, slash));
  if (parent == nullptr || !parent->loaded) {
    return nullptr;
  }
  list(*parent);
  return parent;
}

std::vector<FolderTree::Row> FolderTree::visibleRows() const {
  std::vector<Row> rows;
  if (root_ == nullptr) {
    return rows;
  }
  struct Walk {
    std::vector<Row> &rows;
    void visit(const Node &node, int depth) {
      rows.push_back(Row{&node, depth});
      if (node.folder && node.expanded) {
        for (const auto &child : node.children) {
          visit(*child, depth + 1);
        }
      }
    }
  };
  Walk{rows}.visit(*root_, 0);
  return rows;
}

} // namespace primec::ui
