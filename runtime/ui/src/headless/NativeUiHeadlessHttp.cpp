// HTTP requests and UUIDs of the headless backend (PS_UI_FEATURE_HTTP).
// Apart from NativeUiHeadlessCanvas.cpp so that file stays under the source size limit.

#include "NativeUiHeadlessCanvasHelpers.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace primec::ui::headless::detail;

namespace fs = std::filesystem;

namespace {
// The fixture file that answers `url`, "" for none.
std::string fixtureFor(const std::string &url) {
  const std::string folder = envText("PS_UI_HTTP_FIXTURES");
  const size_t scheme = url.find("://");
  if (folder.empty() || scheme == std::string::npos) {
    return {};
  }
  const size_t pathStart = url.find('/', scheme + 3);
  std::string path = pathStart == std::string::npos ? "/" : url.substr(pathStart);
  const size_t question = path.find('?');
  std::string query = question == std::string::npos ? std::string() : path.substr(question + 1);
  path = path.substr(0, question);
  fs::path file = fs::path(folder) / path.substr(1);
  std::error_code error;
  if (fs::is_directory(file, error)) {
    file /= "index";
  }
  // A file for one query wins over the file of the path: `items__IncludeItemTypes_Audio` (the query with every byte
  // that is not a letter or digit as '_', the parameters that carry secrets left out).
  std::string keyed;
  for (const std::string &part : split(query, '&')) {
    if (part.empty() || part.rfind("api_key=", 0) == 0 || part.rfind("X-Plex-Token=", 0) == 0) {
      continue;
    }
    keyed += "_";
    for (const char ch : part) {
      keyed += std::isalnum(static_cast<unsigned char>(ch)) != 0 ? ch : '_';
    }
  }
  if (!keyed.empty()) {
    const fs::path withQuery = fs::path(file.string() + "_" + keyed);
    if (fs::is_regular_file(withQuery, error)) {
      return withQuery.string();
    }
  }
  return fs::is_regular_file(file, error) ? file.string() : std::string();
}

bool httpUrl(const char *url) {
  const std::string text = url != nullptr ? url : "";
  return text.rfind("http://", 0) == 0 || text.rfind("https://", 0) == 0;
}
} // namespace

extern "C" {

uint64_t ps_ui_http_get(const char *url, const char *headers) {
  (void)headers;
  const std::string call = "ps_ui_http_get(" + quote(url) + ")";
  if (!usable() || !httpUrl(url)) {
    return loggedHandle(call, 0);
  }
  const uint64_t handle = newHandle();
  const std::string file = fixtureFor(url);
  raise(PS_UI_EVENT_HTTP,
        handle,
        file.empty() ? world().missingStatus : 200,
        file.empty() ? std::string() : readFile(file));
  return loggedHandle(call, handle);
}

// A POST is answered as a GET of the same address is: by the fixture of its path.
uint64_t ps_ui_http_post(const char *url, const char *headers, const char *body) {
  (void)headers;
  (void)body;
  const std::string call = "ps_ui_http_post(" + quote(url) + ")";
  if (!usable() || !httpUrl(url)) {
    return loggedHandle(call, 0);
  }
  const uint64_t handle = newHandle();
  const std::string file = fixtureFor(url);
  raise(PS_UI_EVENT_HTTP,
        handle,
        file.empty() ? world().missingStatus : 200,
        file.empty() ? std::string() : readFile(file));
  return loggedHandle(call, handle);
}

// So is a PUT.
uint64_t ps_ui_http_put(const char *url, const char *headers, const char *body) {
  (void)headers;
  (void)body;
  const std::string call = "ps_ui_http_put(" + quote(url) + ")";
  if (!usable() || !httpUrl(url)) {
    return loggedHandle(call, 0);
  }
  const uint64_t handle = newHandle();
  const std::string file = fixtureFor(url);
  raise(PS_UI_EVENT_HTTP,
        handle,
        file.empty() ? world().missingStatus : 200,
        file.empty() ? std::string() : readFile(file));
  return loggedHandle(call, handle);
}

// Counted, not random, so that a run repeats.
const char *ps_ui_new_uuid(void) {
  State &s = state();
  s.returnedText.clear();
  if (usable()) {
    char text[40];
    std::snprintf(text,
                  sizeof text,
                  "00000000-0000-4000-8000-%012llu",
                  static_cast<unsigned long long>(++world().uuids));
    s.returnedText = text;
  }
  return s.returnedText.c_str();
}

uint64_t ps_ui_http_download(const char *url, const char *headers, const char *path) {
  (void)headers;
  const std::string call = "ps_ui_http_download(" + quote(url) + ", " + quote(path) + ")";
  if (!usable() || !httpUrl(url) || path == nullptr || *path == '\0') {
    return loggedHandle(call, 0);
  }
  const uint64_t handle = newHandle();
  const std::string file = fixtureFor(url);
  int32_t status = world().missingStatus;
  if (!file.empty()) {
    std::error_code error;
    fs::create_directories(fs::path(path).parent_path(), error);
    fs::copy_file(file, path, fs::copy_options::overwrite_existing, error);
    status = error ? 0 : 200;
    // The accent sidecar of an image travels with it.
    std::error_code ignored;
    if (fs::is_regular_file(file + ".accent", ignored)) {
      fs::copy_file(file + ".accent",
                    std::string(path) + ".accent",
                    fs::copy_options::overwrite_existing,
                    ignored);
    }
  }
  raise(PS_UI_EVENT_HTTP, handle, status, path);
  return loggedHandle(call, handle);
}

} // extern "C"
