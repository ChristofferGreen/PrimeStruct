// What the ACME tests share (test_acme.cpp): the host side of the ACME client bound as VM host functions (the shim of
// stdlib/std/net/native/acme_shim.cpp, and the parts of /std/os the manager adds), which the VM runs the fixtures with.
#pragma once

#include "tests/unit/backend_host/tls_test_support.h"

extern "C" {
int64_t acme_key_new(uint8_t *out, uint64_t capacity);
int64_t acme_jwk(uint8_t *key, uint64_t keyLength, uint8_t *out, uint64_t capacity);
int64_t acme_base64url(uint8_t *data, uint64_t length, uint8_t *out, uint64_t capacity);
int64_t acme_sha256_base64url(uint8_t *data, uint64_t length, uint8_t *out, uint64_t capacity);
int64_t acme_sign(uint8_t *key,
                  uint64_t keyLength,
                  uint8_t *data,
                  uint64_t length,
                  uint8_t *out,
                  uint64_t capacity);
int64_t acme_csr(uint8_t *key,
                 uint64_t keyLength,
                 uint8_t *names,
                 uint64_t namesLength,
                 uint8_t *out,
                 uint64_t capacity);
int64_t acme_certificate_time(uint8_t *pem, uint64_t length, int32_t which);
int32_t
acme_certificate_covers(uint8_t *pem, uint64_t length, uint8_t *names, uint64_t namesLength);
}

namespace tlstest {

// Binds the functions an ACME program calls that `makeHosts` does not: the shim, and /std/os `wallSeconds`,
// `writeFileAtomic`, `makeDirectories` and `removeFile` (written here with std::filesystem; the optexe programs use
// stdlib/std/os/os_posix.cpp).
inline void addAcmeHosts(VmHostFunctions &hosts) {
  bindHost(hosts, "acme_key_new", {Buffer, U64}, I64, [](const uint64_t *a) {
    return slot(acme_key_new(bytesOf(a[0]), a[1]));
  });
  bindHost(hosts, "acme_jwk", {Buffer, U64, Buffer, U64}, I64, [](const uint64_t *a) {
    return slot(acme_jwk(bytesOf(a[0]), a[1], bytesOf(a[2]), a[3]));
  });
  bindHost(hosts, "acme_base64url", {Buffer, U64, Buffer, U64}, I64, [](const uint64_t *a) {
    return slot(acme_base64url(bytesOf(a[0]), a[1], bytesOf(a[2]), a[3]));
  });
  bindHost(hosts, "acme_sha256_base64url", {Buffer, U64, Buffer, U64}, I64, [](const uint64_t *a) {
    return slot(acme_sha256_base64url(bytesOf(a[0]), a[1], bytesOf(a[2]), a[3]));
  });
  bindHost(hosts, "acme_sign", {Buffer, U64, Buffer, U64, Buffer, U64}, I64, [](const uint64_t *a) {
    return slot(acme_sign(bytesOf(a[0]), a[1], bytesOf(a[2]), a[3], bytesOf(a[4]), a[5]));
  });
  bindHost(hosts, "acme_csr", {Buffer, U64, Buffer, U64, Buffer, U64}, I64, [](const uint64_t *a) {
    return slot(acme_csr(bytesOf(a[0]), a[1], bytesOf(a[2]), a[3], bytesOf(a[4]), a[5]));
  });
  bindHost(hosts, "acme_certificate_time", {Buffer, U64, I32}, I64, [](const uint64_t *a) {
    return slot(acme_certificate_time(bytesOf(a[0]), a[1], i32Of(a[2])));
  });
  bindHost(
      hosts, "acme_certificate_covers", {Buffer, U64, Buffer, U64}, I32, [](const uint64_t *a) {
        return slot(acme_certificate_covers(bytesOf(a[0]), a[1], bytesOf(a[2]), a[3]));
      });
  bindHost(hosts, "ps_os_wall_seconds", {}, I64, [](const uint64_t *) {
    using namespace std::chrono;
    return slot(duration_cast<seconds>(system_clock::now().time_since_epoch()).count());
  });
  bindHost(hosts,
           "ps_os_write_file_atomic",
           {IrHostValueKind::Text, Buffer, U64, I32},
           I32,
           [](const uint64_t *a) {
             const std::filesystem::path path{std::string(textOf(a[0]))};
             std::filesystem::path temporary = path;
             temporary += ".tmp";
             {
               std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
               file.write(reinterpret_cast<const char *>(bytesOf(a[1])),
                          static_cast<std::streamsize>(a[2]));
               if (!file) {
                 return slot(-100 - EIO);
               }
             }
             std::error_code error;
             std::filesystem::rename(temporary, path, error);
             return slot(error ? -100 - error.value() : 0);
           });
  bindHost(hosts, "ps_os_make_directories", {IrHostValueKind::Text}, I32, [](const uint64_t *a) {
    std::error_code error;
    std::filesystem::create_directories(std::string(textOf(a[0])), error);
    return slot(error ? -100 - error.value() : 0);
  });
  bindHost(hosts, "ps_os_remove_file", {IrHostValueKind::Text}, I32, [](const uint64_t *a) {
    std::error_code error;
    std::filesystem::remove(std::string(textOf(a[0])), error);
    return slot(error ? -100 - error.value() : 0);
  });
}

} // namespace tlstest
