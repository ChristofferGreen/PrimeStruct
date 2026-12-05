#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {
// From stdlib/std/os/os_posix.cpp
int32_t ps_os_run_process(const char *program,
                          const char *argsUs,
                          const char *envUs,
                          const char *cwd,
                          int32_t timeoutMs);
const char *ps_os_last_process_stdout(void);
const char *ps_os_last_process_stderr(void);
bool ps_os_last_process_timed_out(void);

// From stdlib/std/os/os_macos.mm
int32_t ps_os_try_create_lock_dir(const char *path);
bool ps_os_is_process_alive(int32_t pid);
int32_t ps_os_clear_stale_lock_dir(const char *path, const char *ownerFileName);
int32_t ps_os_clone_file(const char *src, const char *dst);
int64_t ps_os_measure_tree_private_bytes(const char *path);
const char *ps_os_list_processes_under_path(const char *dirPath);
const char *ps_os_get_cloud_upload_status(const char *path);
int32_t ps_os_evict_cloud_item(const char *path);
const char *ps_os_sha256_file(const char *path);
}

TEST_SUITE_BEGIN("primestruct.os.macos_shims");

namespace {

namespace fs = std::filesystem;

void writeBytes(const fs::path &path, const std::string &data) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  REQUIRE(out.good());
  out.write(data.data(), static_cast<std::streamsize>(data.size()));
  REQUIRE(out.good());
}

std::string readBytes(const fs::path &path) {
  std::ifstream in(path, std::ios::binary);
  REQUIRE(in.good());
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

} // namespace

TEST_CASE("ps_os_run_process resolves PATH, preserves structured argv/envp, captures stdout/stderr") {
  const fs::path dir = primec::testing::testScratchDir("os_run_process_basic");
  fs::create_directories(dir);

  const std::string args =
      std::string("-c\x1f") +
      "pwd; printf '[%s]|[%s]|[%s]' \"$1\" \"$GIT_TERMINAL_PROMPT\" \"$CUSTOM_VAR\"; printf err >&2; exit 4\x1f" +
      "sh\x1fhello\nworld";
  const std::string env = "GIT_TERMINAL_PROMPT=0\x1f" "CUSTOM_VAR=ok";

  const int32_t code = ps_os_run_process("sh", args.c_str(), env.c_str(), dir.c_str(), 5000);
  CHECK(code == 4);
  CHECK_FALSE(ps_os_last_process_timed_out());
  CHECK(std::string(ps_os_last_process_stdout()) ==
        fs::canonical(dir).string() + "\n[hello\nworld]|[0]|[ok]");
  CHECK(std::string(ps_os_last_process_stderr()) == "err");
}

TEST_CASE("ps_os_run_process enforces timeout and kills child process group") {
  const int32_t code = ps_os_run_process("sh", "-c\x1f/bin/sleep 60", "", "", 50);
  CHECK(ps_os_last_process_timed_out());
  CHECK(code < 0);
}

TEST_CASE("atomic lockdir creation, process liveness, and stale lock clearing") {
  const fs::path root = primec::testing::testScratchDir("os_macos_lockdir");
  fs::create_directories(root);
  const fs::path lockDir = root / "ws.lock";
  fs::remove_all(lockDir);

  CHECK(ps_os_try_create_lock_dir(lockDir.c_str()) == 0);
  CHECK(ps_os_try_create_lock_dir(lockDir.c_str()) == 1); // EEXIST

  // Liveness: current process is alive, invalid pid is not.
  CHECK(ps_os_is_process_alive(static_cast<int32_t>(getpid())));
  CHECK_FALSE(ps_os_is_process_alive(0));
  CHECK_FALSE(ps_os_is_process_alive(-1));

  // Spawn a short-lived process, get its PID, wait for it to exit, verify not alive.
  const int32_t exitCode = ps_os_run_process("sh", "-c\x1f" "echo $$", "", "", 5000);
  REQUIRE(exitCode == 0);
  const int32_t deadPid = std::stoi(ps_os_last_process_stdout());
  REQUIRE(deadPid > 0);
  CHECK_FALSE(ps_os_is_process_alive(deadPid));

  // Write owner.json inside the lockdir and clear it atomically.
  writeBytes(lockDir / "owner.json", "{\"pid\":999999}\n");
  CHECK(ps_os_clear_stale_lock_dir(lockDir.c_str(), "owner.json") == 0);
  CHECK_FALSE(fs::exists(lockDir));
  // Clearing an already-absent lockdir succeeds idempotently.
  CHECK(ps_os_clear_stale_lock_dir(lockDir.c_str(), "owner.json") == 0);
}

TEST_CASE("cloneFile performs APFS CoW clone and measureTreePrivateBytes does not double-count") {
  const fs::path root = primec::testing::testScratchDir("os_macos_apfs_clone");
  fs::remove_all(root);
  const fs::path treeBoth = root / "tree_both";
  const fs::path treeCloneOnly = root / "tree_clone_only";
  fs::create_directories(treeBoth);
  fs::create_directories(treeCloneOnly);

  // Create a 256 KiB non-sparse file so APFS allocates real extents.
  const std::string payload(256 * 1024, 'A');
  const fs::path orig = treeBoth / "orig.bin";
  const fs::path cloneInSameTree = treeBoth / "clone.bin";
  writeBytes(orig, payload);

  const int64_t singleSize = ps_os_measure_tree_private_bytes(treeBoth.c_str());
  REQUIRE(singleSize >= 256 * 1024);

  REQUIRE(ps_os_clone_file(orig.c_str(), cloneInSameTree.c_str()) == 0);
  CHECK(readBytes(cloneInSameTree) == payload);

  struct stat stOrig = {};
  struct stat stClone = {};
  REQUIRE(lstat(orig.c_str(), &stOrig) == 0);
  REQUIRE(lstat(cloneInSameTree.c_str(), &stClone) == 0);
  CHECK(stOrig.st_ino != stClone.st_ino);

  // Both original and clone are inside treeBoth: must NOT double-count!
  const int64_t bothSize = ps_os_measure_tree_private_bytes(treeBoth.c_str());
  CHECK(bothSize == singleSize);

  // Clone into a separate tree while original remains outside: private bytes of clone-only tree should be 0.
  const fs::path cloneOutside = treeCloneOnly / "clone_only.bin";
  REQUIRE(ps_os_clone_file(orig.c_str(), cloneOutside.c_str()) == 0);
  const int64_t cloneOnlySize = ps_os_measure_tree_private_bytes(treeCloneOnly.c_str());
  CHECK(cloneOnlySize == 0);
}

TEST_CASE("listProcessesUnderPath detects the current process in its own working directory") {
  const std::string cwd = fs::current_path().string();
  const std::string list = ps_os_list_processes_under_path(cwd.c_str());
  const std::string expectedPrefix = std::to_string(static_cast<int64_t>(getpid())) + "\t";
  CHECK_MESSAGE(list.find(expectedPrefix) != std::string::npos, "list was:\n" << list);
}

TEST_CASE("sha256File matches standard NIST test vectors") {
  const fs::path root = primec::testing::testScratchDir("os_macos_sha256");
  fs::create_directories(root);

  const fs::path emptyFile = root / "empty.bin";
  writeBytes(emptyFile, "");
  CHECK(std::string(ps_os_sha256_file(emptyFile.c_str())) ==
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

  const fs::path abcFile = root / "abc.txt";
  writeBytes(abcFile, "abc");
  CHECK(std::string(ps_os_sha256_file(abcFile.c_str())) ==
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  CHECK(std::string(ps_os_sha256_file((root / "does_not_exist").c_str())).empty());
}

TEST_CASE("getCloudUploadStatus reports not_ubiquitous for a regular local file") {
  const fs::path root = primec::testing::testScratchDir("os_macos_cloud_status");
  fs::create_directories(root);
  const fs::path localFile = root / "local.txt";
  writeBytes(localFile, "local data");

  CHECK(std::string(ps_os_get_cloud_upload_status(localFile.c_str())) == "not_ubiquitous");
}

TEST_SUITE_END();
