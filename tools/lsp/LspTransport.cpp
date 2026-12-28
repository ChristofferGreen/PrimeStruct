#include "LspTransport.h"

#include <cctype>
#include <charconv>
#include <filesystem>

namespace primec::lsp {
namespace {

constexpr size_t MaxLspMessageBytes = 64 * 1024 * 1024;

std::string toLowerAscii(std::string_view input) {
  std::string out(input);
  for (char &ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

std::string_view trimAscii(std::string_view input) {
  while (!input.empty() &&
         (input.front() == ' ' || input.front() == '\t' || input.front() == '\r')) {
    input.remove_prefix(1);
  }
  while (!input.empty() && (input.back() == ' ' || input.back() == '\t' || input.back() == '\r')) {
    input.remove_suffix(1);
  }
  return input;
}

int hexValue(char ch) {
  if (ch >= '0' && ch <= '9') {
    return ch - '0';
  }
  if (ch >= 'a' && ch <= 'f') {
    return 10 + (ch - 'a');
  }
  if (ch >= 'A' && ch <= 'F') {
    return 10 + (ch - 'A');
  }
  return -1;
}

std::string percentDecode(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (size_t i = 0; i < input.size(); ++i) {
    if (input[i] == '%' && i + 2 < input.size()) {
      const int hi = hexValue(input[i + 1]);
      const int lo = hexValue(input[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    out.push_back(input[i]);
  }
  return out;
}

std::string percentEncodePath(std::string_view input) {
  static constexpr char HexDigits[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(input.size());
  for (unsigned char ch : input) {
    const bool unreserved = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' ||
                            ch == '~' || ch == '/' || ch == ':';
    if (unreserved) {
      out.push_back(static_cast<char>(ch));
    } else {
      out.push_back('%');
      out.push_back(HexDigits[(ch >> 4) & 0x0F]);
      out.push_back(HexDigits[ch & 0x0F]);
    }
  }
  return out;
}

} // namespace

bool readLspMessage(std::istream &in, std::string &payload, std::string &error, bool &eof) {
  payload.clear();
  error.clear();
  eof = false;

  bool hasContentLength = false;
  size_t contentLength = 0;
  std::string line;
  while (true) {
    if (!std::getline(in, line)) {
      if (!hasContentLength && line.empty()) {
        eof = true;
        return false;
      }
      error = "unexpected EOF while reading LSP message headers";
      return false;
    }
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.empty()) {
      break;
    }
    const size_t colon = line.find(':');
    if (colon == std::string::npos) {
      error = "malformed LSP header line";
      return false;
    }
    const std::string key = toLowerAscii(trimAscii(std::string_view(line).substr(0, colon)));
    const std::string_view value = trimAscii(std::string_view(line).substr(colon + 1));
    if (key == "content-length") {
      size_t parsed = 0;
      const auto res = std::from_chars(value.data(), value.data() + value.size(), parsed);
      if (res.ec != std::errc{} || res.ptr != value.data() + value.size()) {
        error = "invalid Content-Length header";
        return false;
      }
      contentLength = parsed;
      hasContentLength = true;
    }
  }
  if (!hasContentLength) {
    error = "missing Content-Length header";
    return false;
  }
  if (contentLength > MaxLspMessageBytes) {
    error = "Content-Length exceeds maximum allowed size";
    return false;
  }
  payload.resize(contentLength);
  if (contentLength > 0) {
    in.read(payload.data(), static_cast<std::streamsize>(contentLength));
    if (static_cast<size_t>(in.gcount()) != contentLength) {
      error = "truncated LSP message body";
      return false;
    }
  }
  return true;
}

std::string frameLspMessage(std::string_view payload) {
  std::string framed = "Content-Length: " + std::to_string(payload.size()) + "\r\n\r\n";
  framed.append(payload);
  return framed;
}

void writeLspMessage(std::ostream &out, const std::string &payload) {
  out << frameLspMessage(payload);
  out.flush();
}

std::string fileUriToPath(std::string_view uri) {
  constexpr std::string_view FileUriPrefix = "file://";
  if (uri.size() < FileUriPrefix.size() || uri.substr(0, FileUriPrefix.size()) != FileUriPrefix) {
    return std::string(uri);
  }
  std::string_view rest = uri.substr(FileUriPrefix.size());
  if (rest.size() >= 9 && rest.substr(0, 9) == "localhost") {
    rest.remove_prefix(9);
  }
  return percentDecode(rest);
}

std::string pathToFileUri(std::string_view path) {
  if (path.size() >= 7 && path.substr(0, 7) == "file://") {
    return std::string(path);
  }
  std::filesystem::path normalized = std::filesystem::path(path).lexically_normal();
  if (!normalized.is_absolute()) {
    normalized = std::filesystem::absolute(normalized).lexically_normal();
  }
  std::string generic = normalized.generic_string();
  if (generic.empty() || generic.front() != '/') {
    return "file:///" + percentEncodePath(generic);
  }
  return "file://" + percentEncodePath(generic);
}

} // namespace primec::lsp
