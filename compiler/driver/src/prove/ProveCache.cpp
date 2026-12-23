#include "ProveCache.h"

#include "primec/support/Sha256.h"

#include <atomic>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <system_error>
#include <thread>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace primec::prove {

namespace {

constexpr const char *EntryHeader = "primec-proof-cache 1";

bool isAnswer(const std::string &line) {
  return line == "sat" || line == "unsat" || line == "unknown";
}

} // namespace

std::string canonicalScript(const std::string &script) {
  std::stringstream lines(script);
  std::string line;
  std::string canonical;
  while (std::getline(lines, line)) {
    while (!line.empty() && (line.back() == ' ' || line.back() == '\r' || line.back() == '\t')) {
      line.pop_back();
    }
    if (line.empty() || line[0] == ';') {
      continue;
    }
    canonical += line;
    canonical += '\n';
  }
  return canonical;
}

std::string
proofCacheKey(const std::string &script, const std::string &solverVersion, uint64_t rlimit) {
  std::string material = "script\n" + canonicalScript(script);
  material += "solver\n" + solverVersion + "\n";
  material += "rlimit\n" + std::to_string(rlimit) + "\n";
  return sha256Hex(material);
}

bool ProofCache::lookup(const std::string &key,
                        size_t expected,
                        std::vector<std::string> &answers) const {
  std::ifstream in(directory_ / (key + ".answers"), std::ios::binary);
  if (!in) {
    return false;
  }
  std::string line;
  if (!std::getline(in, line) || line != EntryHeader || !std::getline(in, line) ||
      line != "key " + key) {
    return false;
  }
  std::vector<std::string> read;
  while (std::getline(in, line) && isAnswer(line)) {
    read.push_back(line);
  }
  // The last line before the end of the file must be the terminator a finished write leaves.
  std::string rest;
  if (line != "end" || std::getline(in, rest) || read.size() != expected) {
    return false;
  }
  answers = std::move(read);
  return true;
}

void ProofCache::store(const std::string &key, const std::vector<std::string> &answers) const {
  std::error_code ec;
  std::filesystem::create_directories(directory_, ec);
  if (ec) {
    std::error_code dirEc;
    if (!std::filesystem::is_directory(directory_, dirEc)) {
      return;
    }
  }
  static std::atomic<uint64_t> nextTempId{0};
  const uint64_t tempId = nextTempId.fetch_add(1, std::memory_order_relaxed);
  const size_t threadHash = std::hash<std::thread::id>{}(std::this_thread::get_id());
  std::string tag = ".tmp";
#if defined(__unix__) || defined(__APPLE__)
  tag += "." + std::to_string(::getpid());
#endif
  tag += "." + std::to_string(threadHash) + "." + std::to_string(tempId);
  const std::filesystem::path finalPath = directory_ / (key + ".answers");
  const std::filesystem::path tempPath = directory_ / (key + ".answers" + tag);
  {
    std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
    if (!out) {
      return;
    }
    out << EntryHeader << "\nkey " << key << "\n";
    for (const std::string &answer : answers) {
      out << answer << "\n";
    }
    out << "end\n";
    out.flush();
    const bool writeOk = static_cast<bool>(out);
    out.close();
    if (!writeOk || out.fail()) {
      std::error_code removeEc;
      std::filesystem::remove(tempPath, removeEc);
      return;
    }
  }
  std::error_code renameEc;
  std::filesystem::rename(tempPath, finalPath, renameEc);
  if (renameEc) {
    std::error_code removeEc;
    std::filesystem::remove(tempPath, removeEc);
  }
}

} // namespace primec::prove
