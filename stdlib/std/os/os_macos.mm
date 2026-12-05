// macOS host side of /std/os/macos (stdlib/std/os/macos.prime), linked into an --emit=optexe program with:
//   --link-arg <stdlib>/std/os/os_macos.mm --link-arg -framework --link-arg Foundation
// Compatible with both ARC and manual retain-release Objective-C++.

#import <Foundation/Foundation.h>

#include <CommonCrypto/CommonDigest.h>
#include <dirent.h>
#include <fcntl.h>
#include <libproc.h>
#include <signal.h>
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits.h>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

thread_local std::string lastProcessesText;
thread_local std::string lastCloudStatusText;
thread_local std::string lastSha256Text;

struct DevIno {
  dev_t dev = 0;
  ino_t ino = 0;
  bool operator<(const DevIno &other) const {
    if (dev != other.dev) {
      return dev < other.dev;
    }
    return ino < other.ino;
  }
};

struct DevClone {
  dev_t dev = 0;
  uint64_t cloneId = 0;
  bool operator<(const DevClone &other) const {
    if (dev != other.dev) {
      return dev < other.dev;
    }
    return cloneId < other.cloneId;
  }
};

struct FileInodeRecord {
  uint64_t pathsInTree = 0;
  nlink_t stNlink = 0;
  int64_t privateSize = 0;
  int64_t allocSize = 0;
  uint64_t cloneId = 0;
  uint32_t cloneRefCnt = 0;
};

struct CloneFamilySummary {
  uint32_t refCnt = 0;
  uint32_t eligibleInTree = 0;
  int64_t maxSharedBytes = 0;
};

void queryApfsAttrs(const char *path, const struct stat &st, FileInodeRecord &rec) {
  const int64_t fallbackBytes = static_cast<int64_t>(st.st_blocks) * 512LL;
  rec.allocSize = fallbackBytes;
  rec.privateSize = fallbackBytes;
  rec.cloneId = 0;
  rec.cloneRefCnt = 0;

  struct attrlist attrs = {};
  attrs.bitmapcount = ATTR_BIT_MAP_COUNT;
  attrs.commonattr = ATTR_CMN_RETURNED_ATTRS;
  attrs.fileattr = ATTR_FILE_ALLOCSIZE;
  attrs.forkattr = ATTR_CMNEXT_PRIVATESIZE | ATTR_CMNEXT_CLONEID | ATTR_CMNEXT_CLONE_REFCNT;

  uint8_t buf[128] = {};
  if (getattrlist(path, &attrs, buf, sizeof(buf), FSOPT_NOFOLLOW | FSOPT_ATTR_CMN_EXTENDED) != 0) {
    return;
  }

  uint32_t totalLen = 0;
  std::memcpy(&totalLen, buf, sizeof(totalLen));
  if (totalLen < sizeof(uint32_t) + sizeof(attribute_set_t) || totalLen > sizeof(buf)) {
    return;
  }

  size_t offset = sizeof(uint32_t);
  attribute_set_t returned = {};
  std::memcpy(&returned, buf + offset, sizeof(returned));
  offset += sizeof(returned);

  if ((returned.fileattr & ATTR_FILE_ALLOCSIZE) != 0 && offset + sizeof(off_t) <= totalLen) {
    off_t val = 0;
    std::memcpy(&val, buf + offset, sizeof(val));
    offset += sizeof(val);
    rec.allocSize = static_cast<int64_t>(val);
  }
  bool gotPrivateSize = false;
  if ((returned.forkattr & ATTR_CMNEXT_PRIVATESIZE) != 0 && offset + sizeof(off_t) <= totalLen) {
    off_t val = 0;
    std::memcpy(&val, buf + offset, sizeof(val));
    offset += sizeof(val);
    rec.privateSize = static_cast<int64_t>(val);
    gotPrivateSize = true;
  }
  if ((returned.forkattr & ATTR_CMNEXT_CLONEID) != 0 && offset + sizeof(uint64_t) <= totalLen) {
    uint64_t val = 0;
    std::memcpy(&val, buf + offset, sizeof(val));
    offset += sizeof(val);
    rec.cloneId = val;
  }
  if ((returned.forkattr & ATTR_CMNEXT_CLONE_REFCNT) != 0 && offset + sizeof(uint32_t) <= totalLen) {
    uint32_t val = 0;
    std::memcpy(&val, buf + offset, sizeof(val));
    offset += sizeof(val);
    rec.cloneRefCnt = val;
  }
  if (!gotPrivateSize) {
    rec.privateSize = rec.allocSize;
  }
}

void recordRegularFile(const char *path,
                       const struct stat &st,
                       std::map<DevIno, FileInodeRecord> &inodes) {
  const DevIno key{st.st_dev, st.st_ino};
  auto it = inodes.find(key);
  if (it != inodes.end()) {
    it->second.pathsInTree += 1;
    return;
  }
  FileInodeRecord rec;
  rec.pathsInTree = 1;
  rec.stNlink = st.st_nlink;
  queryApfsAttrs(path, st, rec);
  inodes.emplace(key, rec);
}

std::string canonicalizeDir(const char *dirPath) {
  char resolved[PATH_MAX];
  std::string path;
  if (realpath(dirPath, resolved) != nullptr) {
    path = resolved;
  } else {
    path = dirPath;
  }
  while (path.size() > 1 && path.back() == '/') {
    path.pop_back();
  }
  return path;
}

bool isPathUnderDir(const std::string &candidate, const std::string &dir) {
  if (candidate.empty() || dir.empty()) {
    return false;
  }
  if (dir == "/") {
    return candidate[0] == '/';
  }
  if (candidate == dir) {
    return true;
  }
  return candidate.size() > dir.size() &&
         candidate.compare(0, dir.size(), dir) == 0 &&
         candidate[dir.size()] == '/';
}

} // namespace

extern "C" {

// Atomically creates lock directory `path` (mode 0700).
// Returns 0 on success, 1 if it already exists (EEXIST), or -100 - errno on other error.
int32_t ps_os_try_create_lock_dir(const char *path) {
  if (path == nullptr || *path == '\0') {
    return -100 - EINVAL;
  }
  if (mkdir(path, 0700) == 0) {
    return 0;
  }
  if (errno == EEXIST) {
    return 1;
  }
  return -100 - errno;
}

// Returns true if process `pid` exists (kill(pid, 0) == 0 or errno == EPERM), false otherwise (ESRCH or invalid pid).
bool ps_os_is_process_alive(int32_t pid) {
  if (pid <= 0) {
    return false;
  }
  if (kill(static_cast<pid_t>(pid), 0) == 0) {
    return true;
  }
  return errno == EPERM;
}

// Safely clears a stale lock directory: open(O_RDONLY|O_DIRECTORY|O_NOFOLLOW) -> flock(LOCK_EX) -> verify inode
// matches lstat(path) -> unlink ownerFileName -> rmdir(path).
// Returns 0 if cleared (or already absent), 1 if the lock dir was concurrently replaced (inode mismatch),
// or -100 - errno on error.
int32_t ps_os_clear_stale_lock_dir(const char *path, const char *ownerFileName) {
  if (path == nullptr || *path == '\0') {
    return -100 - EINVAL;
  }
  const int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) {
    return errno == ENOENT ? 0 : -100 - errno;
  }
  if (flock(fd, LOCK_EX) != 0) {
    const int err = errno;
    close(fd);
    return -100 - err;
  }

  struct stat fdStat = {};
  if (fstat(fd, &fdStat) != 0) {
    const int err = errno;
    flock(fd, LOCK_UN);
    close(fd);
    return -100 - err;
  }
  struct stat pathStat = {};
  if (lstat(path, &pathStat) != 0) {
    const int err = errno;
    flock(fd, LOCK_UN);
    close(fd);
    return err == ENOENT ? 0 : -100 - err;
  }
  if (fdStat.st_dev != pathStat.st_dev || fdStat.st_ino != pathStat.st_ino) {
    flock(fd, LOCK_UN);
    close(fd);
    return 1;
  }

  if (ownerFileName != nullptr && *ownerFileName != '\0') {
    if (unlinkat(fd, ownerFileName, 0) != 0 && errno != ENOENT) {
      const int err = errno;
      flock(fd, LOCK_UN);
      close(fd);
      return -100 - err;
    }
  }
  if (rmdir(path) != 0 && errno != ENOENT) {
    const int err = errno;
    flock(fd, LOCK_UN);
    close(fd);
    return -100 - err;
  }

  flock(fd, LOCK_UN);
  close(fd);
  return 0;
}

// APFS copy-on-write clone of `src` to `dst`. Returns 0 on success or -100 - errno on error.
int32_t ps_os_clone_file(const char *src, const char *dst) {
  if (src == nullptr || *src == '\0' || dst == nullptr || *dst == '\0') {
    return -100 - EINVAL;
  }
  if (clonefile(src, dst, 0) == 0) {
    return 0;
  }
  return -100 - errno;
}

// Honest APFS disk accounting for a directory tree (or single file) at `path`.
// Deduplicates hard links by (st_dev, st_ino), counts only inodes where paths_in_tree >= st_nlink,
// sums ATTR_CMNEXT_PRIVATESIZE, and adds shared bytes once for each wholly-contained clone family
// (eligible inodes in tree >= ATTR_CMNEXT_CLONE_REFCNT).
// Returns bytes (>= 0) on success, or -100 - errno on error.
int64_t ps_os_measure_tree_private_bytes(const char *path) {
  if (path == nullptr || *path == '\0') {
    return -100 - EINVAL;
  }
  struct stat rootStat = {};
  if (lstat(path, &rootStat) != 0) {
    return -100 - errno;
  }

  std::map<DevIno, FileInodeRecord> inodes;
  if (S_ISREG(rootStat.st_mode)) {
    recordRegularFile(path, rootStat, inodes);
  } else if (S_ISDIR(rootStat.st_mode)) {
    std::vector<std::string> stack;
    stack.emplace_back(path);
    while (!stack.empty()) {
      std::string dirPath = std::move(stack.back());
      stack.pop_back();
      DIR *dir = opendir(dirPath.c_str());
      if (dir == nullptr) {
        continue;
      }
      while (struct dirent *entry = readdir(dir)) {
        if (std::strcmp(entry->d_name, ".") == 0 || std::strcmp(entry->d_name, "..") == 0) {
          continue;
        }
        std::string child = dirPath;
        if (!child.empty() && child.back() != '/') {
          child.push_back('/');
        }
        child += entry->d_name;

        struct stat st = {};
        if (lstat(child.c_str(), &st) != 0) {
          continue;
        }
        if (S_ISDIR(st.st_mode)) {
          stack.push_back(std::move(child));
        } else if (S_ISREG(st.st_mode)) {
          recordRegularFile(child.c_str(), st, inodes);
        }
      }
      closedir(dir);
    }
  } else {
    return 0;
  }

  int64_t totalBytes = 0;
  std::map<DevClone, CloneFamilySummary> families;
  for (const auto &entry : inodes) {
    const DevIno &key = entry.first;
    const FileInodeRecord &rec = entry.second;
    if (rec.pathsInTree < static_cast<uint64_t>(rec.stNlink)) {
      continue;
    }
    totalBytes += rec.privateSize;
    if (rec.cloneId != 0 && rec.cloneRefCnt > 1) {
      const int64_t shared = std::max<int64_t>(0, rec.allocSize - rec.privateSize);
      auto &fam = families[DevClone{key.dev, rec.cloneId}];
      fam.refCnt = std::max(fam.refCnt, rec.cloneRefCnt);
      fam.eligibleInTree += 1;
      fam.maxSharedBytes = std::max(fam.maxSharedBytes, shared);
    }
  }
  for (const auto &entry : families) {
    const CloneFamilySummary &fam = entry.second;
    if (fam.refCnt > 0 && fam.eligibleInTree >= fam.refCnt) {
      totalBytes += fam.maxSharedBytes;
    }
  }
  return totalBytes;
}

// Lists processes whose current working directory is at or under `dirPath`.
// Returns newline-delimited lines of "pid\tname\tcwd" (valid until the next call on this thread).
const char *ps_os_list_processes_under_path(const char *dirPath) {
  lastProcessesText.clear();
  if (dirPath == nullptr || *dirPath == '\0') {
    return lastProcessesText.c_str();
  }
  const std::string targetDir = canonicalizeDir(dirPath);

  int byteCount = proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0);
  if (byteCount <= 0) {
    return lastProcessesText.c_str();
  }
  std::vector<pid_t> pids(static_cast<size_t>(byteCount / static_cast<int>(sizeof(pid_t))) + 64);
  byteCount = proc_listpids(PROC_ALL_PIDS, 0, pids.data(),
                            static_cast<int>(pids.size() * sizeof(pid_t)));
  if (byteCount <= 0) {
    return lastProcessesText.c_str();
  }
  const size_t count = static_cast<size_t>(byteCount) / sizeof(pid_t);
  for (size_t i = 0; i < count; ++i) {
    const pid_t pid = pids[i];
    if (pid <= 0) {
      continue;
    }
    struct proc_vnodepathinfo vpi = {};
    const int got = proc_pidinfo(pid, PROC_PIDVNODEPATHINFO, 0, &vpi, static_cast<int>(sizeof(vpi)));
    if (got != static_cast<int>(sizeof(vpi))) {
      continue;
    }
    std::string cwd(vpi.pvi_cdir.vip_path);
    while (cwd.size() > 1 && cwd.back() == '/') {
      cwd.pop_back();
    }
    if (!isPathUnderDir(cwd, targetDir)) {
      continue;
    }
    char nameBuf[2 * MAXCOMLEN] = {};
    std::string name;
    if (proc_name(pid, nameBuf, static_cast<uint32_t>(sizeof(nameBuf))) > 0 && nameBuf[0] != '\0') {
      name = nameBuf;
    } else {
      char pathBuf[PROC_PIDPATHINFO_MAXSIZE] = {};
      if (proc_pidpath(pid, pathBuf, static_cast<uint32_t>(sizeof(pathBuf))) > 0 && pathBuf[0] != '\0') {
        const char *slash = std::strrchr(pathBuf, '/');
        name = slash != nullptr ? (slash + 1) : pathBuf;
      } else {
        name = "?";
      }
    }
    lastProcessesText += std::to_string(static_cast<int64_t>(pid));
    lastProcessesText.push_back('\t');
    lastProcessesText += name;
    lastProcessesText.push_back('\t');
    lastProcessesText += cwd;
    lastProcessesText.push_back('\n');
  }
  return lastProcessesText.c_str();
}

// Queries Foundation File Provider / ubiquitous item upload status for `path`.
// Returns "uploaded", "uploading", "not_ubiquitous", or "error:<msg>".
const char *ps_os_get_cloud_upload_status(const char *path) {
  lastCloudStatusText.clear();
  if (path == nullptr || *path == '\0') {
    lastCloudStatusText = "error:empty path";
    return lastCloudStatusText.c_str();
  }
  @autoreleasepool {
    NSString *nsPath = [NSString stringWithUTF8String:path];
    if (nsPath == nil) {
      lastCloudStatusText = "error:invalid utf-8 path";
      return lastCloudStatusText.c_str();
    }
    NSURL *url = [NSURL fileURLWithPath:nsPath];
    NSNumber *isUbiquitous = nil;
    NSError *err = nil;
    if (![url getResourceValue:&isUbiquitous forKey:NSURLIsUbiquitousItemKey error:&err]) {
      const char *msg = err != nil ? [[err localizedDescription] UTF8String] : "unknown error";
      lastCloudStatusText = std::string("error:") + (msg != nullptr ? msg : "unknown error");
      return lastCloudStatusText.c_str();
    }
    if (isUbiquitous == nil || ![isUbiquitous boolValue]) {
      lastCloudStatusText = "not_ubiquitous";
      return lastCloudStatusText.c_str();
    }

    NSError *uploadErr = nil;
    err = nil;
    if ([url getResourceValue:&uploadErr forKey:NSURLUbiquitousItemUploadingErrorKey error:&err] &&
        uploadErr != nil) {
      const char *msg = [[uploadErr localizedDescription] UTF8String];
      lastCloudStatusText = std::string("error:") + (msg != nullptr ? msg : "upload error");
      return lastCloudStatusText.c_str();
    }

    NSNumber *isUploaded = nil;
    err = nil;
    if (![url getResourceValue:&isUploaded forKey:NSURLUbiquitousItemIsUploadedKey error:&err]) {
      const char *msg = err != nil ? [[err localizedDescription] UTF8String] : "unknown error";
      lastCloudStatusText = std::string("error:") + (msg != nullptr ? msg : "unknown error");
      return lastCloudStatusText.c_str();
    }
    if (isUploaded != nil && [isUploaded boolValue]) {
      lastCloudStatusText = "uploaded";
    } else {
      lastCloudStatusText = "uploading";
    }
  }
  return lastCloudStatusText.c_str();
}

// Evicts the local copy of a ubiquitous (File Provider / OneDrive / iCloud) item at `path`.
// Returns 0 on success, or a negative error code on failure.
int32_t ps_os_evict_cloud_item(const char *path) {
  if (path == nullptr || *path == '\0') {
    return -100 - EINVAL;
  }
  @autoreleasepool {
    NSString *nsPath = [NSString stringWithUTF8String:path];
    if (nsPath == nil) {
      return -100 - EINVAL;
    }
    NSURL *url = [NSURL fileURLWithPath:nsPath];
    NSError *err = nil;
    const BOOL ok = [[NSFileManager defaultManager] evictUbiquitousItemAtURL:url error:&err];
    if (ok) {
      return 0;
    }
    if (err != nil) {
      const int64_t code = static_cast<int64_t>([err code]);
      return code > 0 ? -1000 - static_cast<int32_t>(code) : -1000;
    }
    return -1;
  }
}

// Computes the SHA-256 digest of the file at `path` using CommonCrypto, returning a lowercase
// 64-character hex string, or "" if the file cannot be read.
const char *ps_os_sha256_file(const char *path) {
  lastSha256Text.clear();
  if (path == nullptr || *path == '\0') {
    return lastSha256Text.c_str();
  }
  const int fd = open(path, O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    return lastSha256Text.c_str();
  }
  CC_SHA256_CTX ctx;
  CC_SHA256_Init(&ctx);
  uint8_t buf[65536];
  for (;;) {
    const ssize_t got = read(fd, buf, sizeof(buf));
    if (got > 0) {
      CC_SHA256_Update(&ctx, buf, static_cast<CC_LONG>(got));
      continue;
    }
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got < 0) {
      close(fd);
      return lastSha256Text.c_str();
    }
    break;
  }
  close(fd);

  unsigned char digest[CC_SHA256_DIGEST_LENGTH];
  CC_SHA256_Final(digest, &ctx);
  static const char hex[] = "0123456789abcdef";
  lastSha256Text.reserve(CC_SHA256_DIGEST_LENGTH * 2);
  for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; ++i) {
    lastSha256Text.push_back(hex[(digest[i] >> 4) & 0x0F]);
    lastSha256Text.push_back(hex[digest[i] & 0x0F]);
  }
  return lastSha256Text.c_str();
}

} // extern "C"
