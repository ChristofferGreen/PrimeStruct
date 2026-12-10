#pragma once

// The source file a project folder is compiled from, as a path relative to the folder (ps_ui_project_entry in
// primec/ui/NativeUi.h): `main.prime`; else the first file `make.prime` names as a string ending in `.prime` (a read
// of the script's text, never a run of it); else the first `.prime` file at the top of the folder in sorted order (`make.prime` itself is never the entry).

#include <string>

namespace primec::ui {

// The entry of the folder `folder`, or "" when it holds no `.prime` file to start from.
std::string projectEntry(const std::string &folder);

// The first string literal of the text `script` that ends in `.prime`, is not `make.prime` and is a plain relative path
// (no `..`, no leading `/`, no backslash); "" for none.
std::string firstNamedSource(const std::string &script);

// The bytes of the file `path`; "" for a file that is missing or cannot be read (ps_ui_read_text).
std::string readTextFile(const std::string &path);

// Writes `text` to the file `path`, making its folder when that is missing; false when it cannot (ps_ui_write_text).
bool writeTextFile(const std::string &path, const std::string &text);

} // namespace primec::ui
