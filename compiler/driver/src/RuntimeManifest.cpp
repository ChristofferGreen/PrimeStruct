#include "primec/pipeline/RuntimeManifest.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <utility>

namespace primec {

namespace {

struct JsonValue {
  enum class Kind { Null, Bool, Number, String, Array, Object };
  Kind kind = Kind::Null;
  bool boolean = false;
  double number = 0;
  std::string text;
  std::vector<JsonValue> items;
  std::vector<std::pair<std::string, JsonValue>> members;

  const JsonValue *find(const std::string &key) const {
    for (const auto &member : members) {
      if (member.first == key) {
        return &member.second;
      }
    }
    return nullptr;
  }
};

class JsonReader {
public:
  explicit JsonReader(const std::string &text) : text_(text) {
  }

  bool parse(JsonValue &out, std::string &error) {
    skipSpace();
    if (!parseValue(out, 0)) {
      error = error_ + " at offset " + std::to_string(pos_);
      return false;
    }
    skipSpace();
    if (pos_ != text_.size()) {
      error = "unexpected trailing text in JSON at offset " + std::to_string(pos_);
      return false;
    }
    return true;
  }

private:
  const std::string &text_;
  size_t pos_ = 0;
  std::string error_;

  bool fail(const std::string &message) {
    error_ = message;
    return false;
  }

  void skipSpace() {
    while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_])) != 0) {
      ++pos_;
    }
  }

  bool consume(char c) {
    if (pos_ < text_.size() && text_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }

  bool consumeLiteral(const char *word) {
    size_t i = 0;
    while (word[i] != '\0') {
      if (pos_ + i >= text_.size() || text_[pos_ + i] != word[i]) {
        return false;
      }
      ++i;
    }
    pos_ += i;
    return true;
  }

  bool parseString(std::string &out) {
    if (!consume('"')) {
      return fail("expected '\"'");
    }
    out.clear();
    while (pos_ < text_.size()) {
      const char c = text_[pos_++];
      if (c == '"') {
        return true;
      }
      if (c == '\\') {
        if (pos_ >= text_.size()) {
          return fail("unterminated escape sequence");
        }
        const char esc = text_[pos_++];
        switch (esc) {
        case '"':
        case '\\':
        case '/':
          out += esc;
          break;
        case 'b':
          out += '\b';
          break;
        case 'f':
          out += '\f';
          break;
        case 'n':
          out += '\n';
          break;
        case 'r':
          out += '\r';
          break;
        case 't':
          out += '\t';
          break;
        case 'u': {
          if (pos_ + 4 > text_.size()) {
            return fail("invalid \\u escape");
          }
          unsigned code = 0;
          for (int i = 0; i < 4; ++i) {
            const char h = text_[pos_++];
            code <<= 4;
            if (h >= '0' && h <= '9') {
              code |= static_cast<unsigned>(h - '0');
            } else if (h >= 'a' && h <= 'f') {
              code |= static_cast<unsigned>(h - 'a' + 10);
            } else if (h >= 'A' && h <= 'F') {
              code |= static_cast<unsigned>(h - 'A' + 10);
            } else {
              return fail("invalid hex digit in \\u escape");
            }
          }
          if (code < 0x80) {
            out += static_cast<char>(code);
          } else if (code < 0x800) {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
          } else {
            out += static_cast<char>(0xE0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
          }
          break;
        }
        default:
          return fail("unsupported escape sequence");
        }
      } else {
        out += c;
      }
    }
    return fail("unterminated string");
  }

  bool parseNumber(double &out) {
    const size_t start = pos_;
    if (pos_ < text_.size() && text_[pos_] == '-') {
      ++pos_;
    }
    if (pos_ >= text_.size() || std::isdigit(static_cast<unsigned char>(text_[pos_])) == 0) {
      return fail("expected number");
    }
    while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_])) != 0) {
      ++pos_;
    }
    if (pos_ < text_.size() && text_[pos_] == '.') {
      ++pos_;
      while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_])) != 0) {
        ++pos_;
      }
    }
    const std::string slice = text_.substr(start, pos_ - start);
    char *end = nullptr;
    out = std::strtod(slice.c_str(), &end);
    if (end == slice.c_str()) {
      return fail("invalid number");
    }
    return true;
  }

  bool parseArray(JsonValue &out, int depth) {
    out.kind = JsonValue::Kind::Array;
    if (!consume('[')) {
      return fail("expected '['");
    }
    skipSpace();
    if (consume(']')) {
      return true;
    }
    while (true) {
      skipSpace();
      JsonValue item;
      if (!parseValue(item, depth + 1)) {
        return false;
      }
      out.items.push_back(std::move(item));
      skipSpace();
      if (consume(']')) {
        return true;
      }
      if (!consume(',')) {
        return fail("expected ',' or ']'");
      }
    }
  }

  bool parseObject(JsonValue &out, int depth) {
    out.kind = JsonValue::Kind::Object;
    if (!consume('{')) {
      return fail("expected '{'");
    }
    skipSpace();
    if (consume('}')) {
      return true;
    }
    while (true) {
      skipSpace();
      std::string key;
      if (!parseString(key)) {
        return false;
      }
      skipSpace();
      if (!consume(':')) {
        return fail("expected ':'");
      }
      skipSpace();
      JsonValue val;
      if (!parseValue(val, depth + 1)) {
        return false;
      }
      out.members.emplace_back(std::move(key), std::move(val));
      skipSpace();
      if (consume('}')) {
        return true;
      }
      if (!consume(',')) {
        return fail("expected ',' or '}'");
      }
    }
  }

  bool parseValue(JsonValue &out, int depth) {
    if (depth > 32) {
      return fail("JSON nesting too deep");
    }
    if (pos_ >= text_.size()) {
      return fail("unexpected end of JSON");
    }
    const char c = text_[pos_];
    if (c == '"') {
      out.kind = JsonValue::Kind::String;
      return parseString(out.text);
    }
    if (c == '{') {
      return parseObject(out, depth);
    }
    if (c == '[') {
      return parseArray(out, depth);
    }
    if (c == 't' && consumeLiteral("true")) {
      out.kind = JsonValue::Kind::Bool;
      out.boolean = true;
      return true;
    }
    if (c == 'f' && consumeLiteral("false")) {
      out.kind = JsonValue::Kind::Bool;
      out.boolean = false;
      return true;
    }
    if (c == 'n' && consumeLiteral("null")) {
      out.kind = JsonValue::Kind::Null;
      return true;
    }
    if (c == '-' || std::isdigit(static_cast<unsigned char>(c)) != 0) {
      out.kind = JsonValue::Kind::Number;
      return parseNumber(out.number);
    }
    return fail("unexpected character in JSON");
  }
};

std::string stringField(const JsonValue &object, const std::string &key) {
  const JsonValue *field = object.find(key);
  return field != nullptr && field->kind == JsonValue::Kind::String ? field->text : std::string();
}

std::vector<std::string> stringList(const JsonValue &object, const std::string &key) {
  std::vector<std::string> out;
  const JsonValue *field = object.find(key);
  if (field == nullptr || field->kind != JsonValue::Kind::Array) {
    return out;
  }
  for (const JsonValue &item : field->items) {
    if (item.kind == JsonValue::Kind::String) {
      out.push_back(item.text);
    }
  }
  return out;
}

std::string availableRuntimeNames(const RuntimeManifest &manifest) {
  std::string names;
  for (const auto &entry : manifest.runtimes) {
    if (!names.empty()) {
      names += ", ";
    }
    names += entry.first;
  }
  return names.empty() ? std::string("(none)") : names;
}

void pushUnique(std::vector<std::string> &target,
                std::set<std::string> &seen,
                const std::string &value) {
  if (seen.insert(value).second) {
    target.push_back(value);
  }
}

bool collectComponent(const RuntimeManifest &manifest,
                      const std::string &name,
                      bool checkFilesExist,
                      std::set<std::string> &visiting,
                      std::set<std::string> &visited,
                      std::vector<std::string> &includeDirs,
                      std::set<std::string> &seenIncludes,
                      std::vector<std::string> &staticLibs,
                      std::set<std::string> &seenLibs,
                      std::vector<std::string> &linkLibs,
                      std::set<std::string> &seenLinkLibs,
                      std::vector<std::string> &frameworks,
                      std::set<std::string> &seenFrameworks,
                      std::string &error) {
  if (visited.count(name) != 0) {
    return true;
  }
  if (visiting.count(name) != 0) {
    error = "runtime dependency cycle involving '" + name + "'";
    return false;
  }
  const auto it = manifest.runtimes.find(name);
  if (it == manifest.runtimes.end()) {
    error = "unknown runtime '" + name + "' (available: " + availableRuntimeNames(manifest) + ")";
    return false;
  }
  const RuntimeComponent &comp = it->second;
  visiting.insert(name);

  // Add this component's archives before its dependencies' archives to satisfy static linker order.
  for (const std::string &inc : comp.includeDirs) {
    pushUnique(includeDirs, seenIncludes, inc);
  }
  for (const std::string &lib : comp.staticLibs) {
    if (checkFilesExist) {
      std::error_code ec;
      if (!std::filesystem::is_regular_file(lib, ec)) {
        const std::string buildDir =
            manifest.buildDir.empty() ? std::string("<build-dir>") : manifest.buildDir;
        const std::string target =
            comp.cmakeTarget.empty() ? std::string("<target>") : comp.cmakeTarget;
        error = "runtime '" + name + "' archive is missing: " + lib + " (build it with: cmake --build " +
                buildDir + " --target " + target + ")";
        return false;
      }
    }
    pushUnique(staticLibs, seenLibs, lib);
  }
  for (const std::string &dep : comp.requiredRuntimes) {
    if (!collectComponent(manifest,
                          dep,
                          checkFilesExist,
                          visiting,
                          visited,
                          includeDirs,
                          seenIncludes,
                          staticLibs,
                          seenLibs,
                          linkLibs,
                          seenLinkLibs,
                          frameworks,
                          seenFrameworks,
                          error)) {
      return false;
    }
  }
  for (const std::string &lib : comp.linkLibs) {
    pushUnique(linkLibs, seenLinkLibs, lib);
  }
  for (const std::string &fw : comp.frameworks) {
    pushUnique(frameworks, seenFrameworks, fw);
  }

  visiting.erase(name);
  visited.insert(name);
  return true;
}

} // namespace

std::vector<std::string> runtimeManifestSearchCandidates(const std::string &selfPath) {
  std::vector<std::string> candidates;
  if (const char *env = std::getenv("PRIMESTRUCT_RUNTIME_MANIFEST");
      env != nullptr && *env != '\0') {
    candidates.push_back(env);
  }
  if (!selfPath.empty()) {
    const std::filesystem::path exeDir = std::filesystem::path(selfPath).parent_path();
    candidates.push_back((exeDir / "runtime-manifest.json").string());
    candidates.push_back(
        (exeDir.parent_path() / "share" / "primestruct" / "runtime-manifest.json").string());
  }
  return candidates;
}

std::string findRuntimeManifestPath(const std::string &selfPath) {
  std::error_code ec;
  for (const std::string &candidate : runtimeManifestSearchCandidates(selfPath)) {
    if (std::filesystem::is_regular_file(candidate, ec)) {
      return candidate;
    }
  }
  return std::string();
}

bool parseRuntimeManifestJson(const std::string &text,
                              RuntimeManifest &manifest,
                              std::string &error) {
  manifest = {};
  JsonValue root;
  JsonReader reader(text);
  if (!reader.parse(root, error)) {
    return false;
  }
  if (root.kind != JsonValue::Kind::Object) {
    error = "runtime-manifest.json root must be an object";
    return false;
  }
  if (const JsonValue *version = root.find("version");
      version != nullptr && version->kind == JsonValue::Kind::Number) {
    manifest.version = static_cast<int>(version->number);
  }
  manifest.buildDir = stringField(root, "build_dir");
  const JsonValue *runtimes = root.find("runtimes");
  if (runtimes == nullptr || runtimes->kind != JsonValue::Kind::Object) {
    error = "runtime-manifest.json must contain a 'runtimes' object";
    return false;
  }
  for (const auto &member : runtimes->members) {
    if (member.second.kind != JsonValue::Kind::Object) {
      error = "runtime entry '" + member.first + "' must be an object";
      return false;
    }
    RuntimeComponent comp;
    comp.includeDirs = stringList(member.second, "include_dirs");
    comp.staticLibs = stringList(member.second, "static_libs");
    comp.dylib = stringField(member.second, "dylib");
    comp.cmakeTarget = stringField(member.second, "cmake_target");
    comp.dylibCmakeTarget = stringField(member.second, "dylib_cmake_target");
    comp.frameworks = stringList(member.second, "frameworks");
    comp.linkLibs = stringList(member.second, "link_libs");
    comp.requiredRuntimes = stringList(member.second, "requires");
    manifest.runtimes[member.first] = std::move(comp);
  }
  return true;
}

bool loadRuntimeManifest(const std::string &path, RuntimeManifest &manifest, std::string &error) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    error = "cannot open runtime manifest: " + path;
    return false;
  }
  const std::string content((std::istreambuf_iterator<char>(file)),
                            std::istreambuf_iterator<char>());
  return parseRuntimeManifestJson(content, manifest, error);
}

bool expandRuntimeLinkArgs(const RuntimeManifest &manifest,
                           const std::vector<std::string> &requestedRuntimes,
                           bool checkFilesExist,
                           std::vector<std::string> &outLinkArgs,
                           std::string &error) {
  outLinkArgs.clear();
  std::set<std::string> visiting;
  std::set<std::string> visited;
  std::vector<std::string> includeDirs;
  std::set<std::string> seenIncludes;
  std::vector<std::string> staticLibs;
  std::set<std::string> seenLibs;
  std::vector<std::string> linkLibs;
  std::set<std::string> seenLinkLibs;
  std::vector<std::string> frameworks;
  std::set<std::string> seenFrameworks;

  for (const std::string &name : requestedRuntimes) {
    if (name.empty()) {
      error = "--runtime requires a non-empty runtime name";
      return false;
    }
    if (!collectComponent(manifest,
                          name,
                          checkFilesExist,
                          visiting,
                          visited,
                          includeDirs,
                          seenIncludes,
                          staticLibs,
                          seenLibs,
                          linkLibs,
                          seenLinkLibs,
                          frameworks,
                          seenFrameworks,
                          error)) {
      return false;
    }
  }

  for (const std::string &inc : includeDirs) {
    outLinkArgs.push_back("-I" + inc);
  }
  for (const std::string &lib : staticLibs) {
    outLinkArgs.push_back(lib);
  }
  for (const std::string &lib : linkLibs) {
    outLinkArgs.push_back("-l" + lib);
  }
  for (const std::string &fw : frameworks) {
    outLinkArgs.push_back("-framework");
    outLinkArgs.push_back(fw);
  }
  return true;
}

void appendDeduplicatedLinkArgs(std::vector<std::string> &linkArgs,
                                const std::vector<std::string> &extraArgs) {
  std::set<std::string> existingSingles;
  std::set<std::string> existingFrameworks;
  for (size_t i = 0; i < linkArgs.size(); ++i) {
    if (linkArgs[i] == "-framework" && i + 1 < linkArgs.size()) {
      existingFrameworks.insert(linkArgs[++i]);
    } else {
      existingSingles.insert(linkArgs[i]);
    }
  }
  for (size_t i = 0; i < extraArgs.size(); ++i) {
    if (extraArgs[i] == "-framework" && i + 1 < extraArgs.size()) {
      const std::string &fw = extraArgs[++i];
      if (existingFrameworks.insert(fw).second) {
        linkArgs.push_back("-framework");
        linkArgs.push_back(fw);
      }
    } else if (existingSingles.insert(extraArgs[i]).second) {
      linkArgs.push_back(extraArgs[i]);
    }
  }
}

bool resolveAndApplyRuntimes(const std::string &selfPath,
                             const std::vector<std::string> &requestedRuntimes,
                             std::vector<std::string> &linkArgs,
                             std::string &error) {
  if (requestedRuntimes.empty()) {
    return true;
  }
  const std::string manifestPath = findRuntimeManifestPath(selfPath);
  if (manifestPath.empty()) {
    error = "cannot locate runtime-manifest.json next to primec (set PRIMESTRUCT_RUNTIME_MANIFEST "
            "to override)";
    return false;
  }
  RuntimeManifest manifest;
  if (!loadRuntimeManifest(manifestPath, manifest, error)) {
    return false;
  }
  std::vector<std::string> expanded;
  if (!expandRuntimeLinkArgs(manifest, requestedRuntimes, true, expanded, error)) {
    return false;
  }
  appendDeduplicatedLinkArgs(linkArgs, expanded);
  return true;
}

} // namespace primec
