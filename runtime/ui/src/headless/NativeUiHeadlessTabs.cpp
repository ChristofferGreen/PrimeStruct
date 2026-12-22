#include "NativeUiHeadlessState.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

// Single-child host Slot container, scrollable IDE TabBar, and TextView destruction for the headless backend.

using namespace primec::ui::headless;
using namespace primec::ui::headless::detail;

namespace {

Control *controlOfKind(uint64_t handle, Control::Kind kind) {
  Control *c = usable() ? control(handle) : nullptr;
  return c != nullptr && c->kind == kind ? c : nullptr;
}

bool isLayoutContainer(const Control *c) {
  return c != nullptr &&
         (c->kind == Control::Kind::Pane || c->kind == Control::Kind::VStack || c->kind == Control::Kind::HStack ||
          c->kind == Control::Kind::ScrollView);
}

bool validWidgetParent(uint64_t parent) {
  if (parent == 0) {
    return true;
  }
  if (liveWindow(parent) != nullptr) {
    return true;
  }
  const Control *c = control(parent);
  return c != nullptr && (c->kind == Control::Kind::Form || isLayoutContainer(c));
}

void attachWidgetToParent(uint64_t handle, uint64_t parent) {
  if (parent == 0) {
    return;
  }
  Control *child = control(handle);
  if (child == nullptr) {
    return;
  }
  if (Control *form = controlOfKind(parent, Control::Kind::Form); form != nullptr) {
    Control::Row row;
    row.kind = Control::Row::Kind::Plain;
    row.control = handle;
    form->rows.push_back(std::move(row));
    child->parent = parent;
    return;
  }
  if (Control *container = control(parent); isLayoutContainer(container)) {
    container->children.push_back(handle);
    child->parent = parent;
    return;
  }
  if (Window *w = liveWindow(parent); w != nullptr) {
    child->ownerWindow = parent;
    if (w->state.content == 0) {
      w->state.content = handle;
    }
  }
}

std::vector<std::string> splitUs(const char *text) {
  std::vector<std::string> parts;
  if (text == nullptr || *text == '\0') {
    return parts;
  }
  const std::string s(text);
  for (size_t from = 0;;) {
    const size_t sep = s.find('\x1F', from);
    if (sep == std::string::npos) {
      parts.push_back(s.substr(from));
      break;
    }
    parts.push_back(s.substr(from, sep - from));
    from = sep + 1;
  }
  return parts;
}

void detachSlotChild(uint64_t slotHandle, Control *slotCtrl) {
  if (slotCtrl == nullptr || slotCtrl->slotContent == 0) {
    return;
  }
  const uint64_t old = slotCtrl->slotContent;
  slotCtrl->slotContent = 0;
  slotCtrl->children.clear();
  State &s = state();
  if (Control *oldCtrl = control(old); oldCtrl != nullptr) {
    if (oldCtrl->parent == slotHandle) {
      oldCtrl->parent = 0;
    }
    return;
  }
  if (TextView *oldTv = textView(old); oldTv != nullptr) {
    if (oldTv->parent == slotHandle) {
      oldTv->parent = 0;
    }
    return;
  }
  if (auto treeIt = s.treeParents.find(old); treeIt != s.treeParents.end() && treeIt->second == slotHandle) {
    s.treeParents.erase(treeIt);
  }
}

bool isSlotAncestorOf(uint64_t candidateAncestor, uint64_t slotHandle) {
  uint64_t cur = slotHandle;
  for (int depth = 0; depth < 64 && cur != 0; ++depth) {
    if (cur == candidateAncestor) {
      return true;
    }
    const Control *c = control(cur);
    cur = c != nullptr ? c->parent : 0;
  }
  return false;
}

} // namespace

extern "C" {

bool ps_ui_text_view_destroy(uint64_t view) {
  const std::string call = "ps_ui_text_view_destroy(" + std::to_string(view) + ")";
  if (!usable()) {
    return loggedFlag(call, false);
  }
  State &s = state();
  const auto it = s.textViews.find(view);
  if (it == s.textViews.end()) {
    return loggedFlag(call, false);
  }
  const uint64_t parentHandle = it->second.parent;
  if (parentHandle != 0) {
    if (Control *p = control(parentHandle); p != nullptr) {
      if (p->slotContent == view) {
        p->slotContent = 0;
      }
      p->children.erase(std::remove(p->children.begin(), p->children.end(), view), p->children.end());
      p->rows.erase(
          std::remove_if(p->rows.begin(), p->rows.end(),
                         [&](const Control::Row &r) { return r.control == view; }),
          p->rows.end());
    }
  }
  for (auto &entry : s.windows) {
    Window &w = entry.second;
    if (w.state.content == view) {
      w.state.content = 0;
      if (w.state.preview) {
        w.state.preview = false;
        w.state.previewMode = PS_UI_PREVIEW_TEXT;
        w.previewPage.clear();
      }
    }
  }
  if (s.focusedWidget == view) {
    s.focusedWidget = 0;
  }
  s.watches.erase(view);
  for (auto kIt = s.keysPassed.begin(); kIt != s.keysPassed.end();) {
    if (kIt->first == view) {
      kIt = s.keysPassed.erase(kIt);
    } else {
      ++kIt;
    }
  }
  eraseTextViewDiagnostics(view);
  s.textViews.erase(it);
  return loggedFlag(call, true);
}

uint64_t ps_ui_slot_create(uint64_t parent) {
  const std::string call = "ps_ui_slot_create(" + std::to_string(parent) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::Slot;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

bool ps_ui_slot_set_content(uint64_t slot, uint64_t child) {
  const std::string call = "ps_ui_slot_set_content(" + std::to_string(slot) + ", " + std::to_string(child) + ")";
  Control *slotCtrl = controlOfKind(slot, Control::Kind::Slot);
  if (slotCtrl == nullptr || child == slot) {
    return loggedFlag(call, false);
  }
  if (child == 0) {
    detachSlotChild(slot, slotCtrl);
    return loggedFlag(call, true);
  }
  if (slotCtrl->slotContent == child) {
    return loggedFlag(call, true);
  }
  if (isSlotAncestorOf(child, slot)) {
    return loggedFlag(call, false);
  }

  State &s = state();
  uint64_t previousSlotParent = 0;
  enum class ChildKind { None, Control, TextView, Tree } childKind = ChildKind::None;

  if (Control *childCtrl = control(child); childCtrl != nullptr) {
    if (childCtrl->parent != 0) {
      const Control *existingParent = control(childCtrl->parent);
      if (existingParent == nullptr || existingParent->kind != Control::Kind::Slot) {
        return loggedFlag(call, false);
      }
      previousSlotParent = childCtrl->parent;
    } else if (childCtrl->ownerWindow != 0 || windowOfControl(child) != 0) {
      return loggedFlag(call, false);
    }
    childKind = ChildKind::Control;
  } else if (TextView *tv = textView(child); tv != nullptr) {
    if (tv->window != 0) {
      return loggedFlag(call, false);
    }
    if (tv->parent != 0) {
      const Control *existingParent = control(tv->parent);
      if (existingParent == nullptr || existingParent->kind != Control::Kind::Slot) {
        return loggedFlag(call, false);
      }
      previousSlotParent = tv->parent;
    }
    childKind = ChildKind::TextView;
  } else if (folderTree(child) != nullptr) {
    if (auto parentIt = s.treeParents.find(child); parentIt != s.treeParents.end()) {
      const Control *existingParent = control(parentIt->second);
      if (existingParent == nullptr || existingParent->kind != Control::Kind::Slot) {
        return loggedFlag(call, false);
      }
      previousSlotParent = parentIt->second;
    }
    childKind = ChildKind::Tree;
  } else {
    return loggedFlag(call, false);
  }

  if (previousSlotParent != 0) {
    detachSlotChild(previousSlotParent, control(previousSlotParent));
  }
  detachSlotChild(slot, slotCtrl);

  slotCtrl->slotContent = child;
  slotCtrl->children.push_back(child);
  if (childKind == ChildKind::Control) {
    control(child)->parent = slot;
  } else if (childKind == ChildKind::TextView) {
    textView(child)->parent = slot;
  } else if (childKind == ChildKind::Tree) {
    s.treeParents[child] = slot;
  }
  return loggedFlag(call, true);
}

uint64_t ps_ui_tab_bar_create(uint64_t parent) {
  const std::string call = "ps_ui_tab_bar_create(" + std::to_string(parent) + ")";
  if (!usable() || !validWidgetParent(parent)) {
    return loggedHandle(call, 0);
  }
  State &s = state();
  const uint64_t handle = s.nextHandle++;
  Control &created = s.controls[handle];
  created.kind = Control::Kind::TabBar;
  created.height = 32;
  attachWidgetToParent(handle, parent);
  return loggedHandle(call, handle);
}

bool ps_ui_tab_bar_clear(uint64_t bar) {
  const std::string call = "ps_ui_tab_bar_clear(" + std::to_string(bar) + ")";
  Control *c = controlOfKind(bar, Control::Kind::TabBar);
  if (c != nullptr) {
    c->tabs.clear();
    c->selectedRowId.clear();
  }
  return loggedFlag(call, c != nullptr);
}

bool ps_ui_tab_bar_add_tab(uint64_t bar,
                           const char *tabId,
                           const char *title,
                           const char *tooltip,
                           bool dirty) {
  const std::string call = "ps_ui_tab_bar_add_tab(" + std::to_string(bar) + ", " + quote(tabId) + ", " +
                           quote(title) + ", " + quote(tooltip) + ", " + flag(dirty) + ")";
  Control *c = controlOfKind(bar, Control::Kind::TabBar);
  if (c == nullptr || tabId == nullptr || *tabId == '\0' || title == nullptr) {
    return loggedFlag(call, false);
  }
  const bool duplicate =
      std::any_of(c->tabs.begin(), c->tabs.end(), [&](const Control::TabItem &t) { return t.id == tabId; });
  if (duplicate) {
    return loggedFlag(call, false);
  }
  Control::TabItem item;
  item.id = tabId;
  item.title = title;
  item.tooltip = tooltip != nullptr ? tooltip : "";
  item.dirty = dirty;
  c->tabs.push_back(std::move(item));
  return loggedFlag(call, true);
}

bool ps_ui_tab_bar_set_tab_dirty(uint64_t bar, const char *tabId, bool dirty) {
  const std::string call =
      "ps_ui_tab_bar_set_tab_dirty(" + std::to_string(bar) + ", " + quote(tabId) + ", " + flag(dirty) + ")";
  Control *c = controlOfKind(bar, Control::Kind::TabBar);
  if (c == nullptr || tabId == nullptr || *tabId == '\0') {
    return loggedFlag(call, false);
  }
  for (Control::TabItem &tab : c->tabs) {
    if (tab.id == tabId) {
      tab.dirty = dirty;
      return loggedFlag(call, true);
    }
  }
  return loggedFlag(call, false);
}

bool ps_ui_tab_bar_set_selected_id(uint64_t bar, const char *tabId) {
  const std::string call = "ps_ui_tab_bar_set_selected_id(" + std::to_string(bar) + ", " + quote(tabId) + ")";
  Control *c = controlOfKind(bar, Control::Kind::TabBar);
  if (c == nullptr || tabId == nullptr) {
    return loggedFlag(call, false);
  }
  if (*tabId == '\0') {
    c->selectedRowId.clear();
    return loggedFlag(call, true);
  }
  const bool found =
      std::any_of(c->tabs.begin(), c->tabs.end(), [&](const Control::TabItem &t) { return t.id == tabId; });
  if (!found) {
    return loggedFlag(call, false);
  }
  c->selectedRowId = tabId;
  return loggedFlag(call, true);
}

const char *ps_ui_tab_bar_selected_id(uint64_t bar) {
  State &s = state();
  const Control *c = controlOfKind(bar, Control::Kind::TabBar);
  s.returnedText = c != nullptr ? c->selectedRowId : "";
  return logged("ps_ui_tab_bar_selected_id(" + std::to_string(bar) + ")", s.returnedText.c_str(),
                quote(s.returnedText));
}

bool ps_ui_tab_bar_set_context_menu(uint64_t bar, const char *itemsUs) {
  const std::string call = "ps_ui_tab_bar_set_context_menu(" + std::to_string(bar) + ", " + quote(itemsUs) + ")";
  Control *c = controlOfKind(bar, Control::Kind::TabBar);
  const bool ok = c != nullptr && itemsUs != nullptr;
  if (ok) {
    c->contextMenu.clear();
    for (const std::string &entry : splitUs(itemsUs)) {
      const size_t tab = entry.find('\t');
      const std::string actionId = tab == std::string::npos ? entry : entry.substr(0, tab);
      if (actionId == "-") {
        c->contextMenu.push_back(Control::ContextMenuItem{"-", "-", true});
        continue;
      }
      if (tab == std::string::npos || tab == 0 || tab + 1 >= entry.size()) {
        continue;
      }
      c->contextMenu.push_back(Control::ContextMenuItem{actionId, entry.substr(tab + 1), false});
    }
  }
  return loggedFlag(call, ok);
}

} // extern "C"
