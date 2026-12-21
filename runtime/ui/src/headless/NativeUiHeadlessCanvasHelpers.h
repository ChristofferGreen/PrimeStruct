#pragma once

// Helpers the canvas, audio, HTTP and miscellaneous sections of the headless native UI backend share
// (NativeUiHeadlessCanvas.cpp, NativeUiHeadlessMisc.cpp, NativeUiHeadlessAudio.cpp, NativeUiHeadlessHttp.cpp).

#include "NativeUiHeadlessState.h"

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace primec::ui::headless::detail {

namespace fs = std::filesystem;

inline CanvasWorld &world() {
  return state().canvas;
}

inline uint64_t newHandle() {
  return state().nextHandle++;
}

inline std::string readFile(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return {};
  }
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

inline std::string envText(const char *name) {
  const char *value = std::getenv(name);
  return value != nullptr ? std::string(value) : std::string();
}

inline void raise(int32_t kind, uint64_t widget, int32_t command, std::string text = std::string()) {
  world().immediate.push_back(ImmediateEvent{kind, widget, command, std::move(text)});
}

inline std::string number(double value) {
  char buffer[32];
  std::snprintf(buffer, sizeof buffer, "%.2f", value);
  std::string text(buffer);
  while (!text.empty() && text.back() == '0') {
    text.pop_back();
  }
  if (!text.empty() && text.back() == '.') {
    text.pop_back();
  }
  return text == "-0" ? "0" : text;
}

// --- Media records ---------------------------------------------------------------------------------------------

inline bool playable(const fs::path &path) {
  std::string extension = path.extension().string();
  for (char &ch : extension) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return extension == ".mp3" || extension == ".flac" || extension == ".m4a" ||
         extension == ".aac" || extension == ".wav" || extension == ".aiff" ||
         extension == ".aif" || extension == ".ogg" || extension == ".alac" || extension == ".opus";
}

inline std::string recordOf(const std::string &location) {
  const std::string sidecar = readFile(location + ".tags");
  if (!sidecar.empty()) {
    std::string record = location + "\x1f";
    for (const char ch : sidecar) {
      if (ch == '\n' || ch == '\r') {
        continue;
      }
      record += ch == '|' ? '\x1f' : ch;
    }
    return record;
  }
  const fs::path path(location);
  if (!fs::is_regular_file(path) || !playable(path)) {
    return {};
  }
  std::string title = path.stem().string();
  std::string track;
  size_t digits = 0;
  while (digits < title.size() && std::isdigit(static_cast<unsigned char>(title[digits])) != 0) {
    ++digits;
  }
  if (digits > 0 && digits < title.size()) {
    track = std::to_string(std::atoi(title.substr(0, digits).c_str()));
    size_t from = digits;
    while (from < title.size() &&
           (title[from] == ' ' || title[from] == '-' || title[from] == '.')) {
      ++from;
    }
    title = title.substr(from);
  }
  std::string format = path.extension().string().substr(1);
  for (char &ch : format) {
    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  }
  const std::string album = path.parent_path().filename().string();
  const std::string artist = path.parent_path().parent_path().filename().string();
  const char us = '\x1f';
  std::string record = location;
  for (const std::string &field : {title,
                                   artist,
                                   album,
                                   std::string(),
                                   std::string(),
                                   std::string(),
                                   track,
                                   std::string(),
                                   std::string(),
                                   std::string(),
                                   format,
                                   std::string(),
                                   std::string()}) {
    record += us;
    record += field;
  }
  return record;
}

// Field `index` of a record (0 is the path).
inline std::string recordField(const std::string &record, int32_t index) {
  size_t from = 0;
  for (int32_t i = 0; i < index; ++i) {
    from = record.find('\x1f', from);
    if (from == std::string::npos) {
      return {};
    }
    ++from;
  }
  const size_t to = record.find('\x1f', from);
  return record.substr(from, to == std::string::npos ? std::string::npos : to - from);
}

inline double hashUnit(const std::string &text, uint32_t salt) {
  uint32_t h = 2166136261u ^ salt;
  for (const char ch : text) {
    h = (h ^ static_cast<unsigned char>(ch)) * 16777619u;
  }
  return (h % 10007) / 10007.0;
}

inline std::vector<std::string> split(const std::string &text, char separator) {
  std::vector<std::string> parts;
  size_t from = 0;
  for (;;) {
    const size_t at = text.find(separator, from);
    parts.push_back(text.substr(from, at == std::string::npos ? std::string::npos : at - from));
    if (at == std::string::npos) {
      return parts;
    }
    from = at + 1;
  }
}

} // namespace primec::ui::headless::detail
