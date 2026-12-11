// The cryptography of the ACME client (stdlib/std/acme/crypto.prime), over OpenSSL 3: ECDSA P-256 keys, the JSON Web Key
// and its thumbprint, ES256 signatures, certificate signing requests, and what the manager needs to know about a
// certificate (when it is valid, which names it covers). Link it with the other shims into an --emit=optexe program, with
// the OpenSSL headers and libraries (scripts/dev/openssl3_flags.sh prints them).
//
// Every function writes into a buffer the caller owns and returns the number of bytes written, or a negative code:
// -1 for an argument that is not usable (an empty or malformed name, a key that is not an ECDSA P-256 key), -2 when the
// buffer is too small, -3 when OpenSSL failed. Nothing here keeps state, so every function may be called from any thread.
#if !__has_include(<openssl/evp.h>)
// Missing headers: pass -I<openssl@3 prefix>/include (scripts/dev/openssl3_flags.sh prints it).
#error                                                                                             \
    "acme_shim.cpp: OpenSSL 3 headers not found (Homebrew: brew install openssl@3; Debian: libssl-dev)"
#endif

#include <openssl/asn1.h>
#include <openssl/bio.h>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/ecdsa.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#if OPENSSL_VERSION_NUMBER < 0x30000000L
#error "acme_shim.cpp: the OpenSSL headers found are older than 3; point -I at openssl@3"
#endif

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr int64_t BadArgument = -1;
constexpr int64_t TooSmall = -2;
constexpr int64_t OpenSslFailed = -3;

template <class T, void (*Free)(T *)> struct Deleter {
  void operator()(T *value) const {
    if (value != nullptr) {
      Free(value);
    }
  }
};

using KeyPtr = std::unique_ptr<EVP_PKEY, Deleter<EVP_PKEY, EVP_PKEY_free>>;
using BioPtr = std::unique_ptr<BIO, Deleter<BIO, BIO_free_all>>;
using CertificatePtr = std::unique_ptr<X509, Deleter<X509, X509_free>>;
using NumberPtr = std::unique_ptr<BIGNUM, Deleter<BIGNUM, BN_free>>;

// `bytes` as unpadded base64url (RFC 4648, section 5).
std::string base64url(const uint8_t *bytes, size_t count) {
  static const char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string text;
  text.reserve((count + 2) / 3 * 4);
  size_t index = 0;
  while (index + 3 <= count) {
    const uint32_t group =
        (uint32_t(bytes[index]) << 16) | (uint32_t(bytes[index + 1]) << 8) | bytes[index + 2];
    text += Alphabet[(group >> 18) & 63];
    text += Alphabet[(group >> 12) & 63];
    text += Alphabet[(group >> 6) & 63];
    text += Alphabet[group & 63];
    index += 3;
  }
  if (count - index == 1) {
    const uint32_t group = uint32_t(bytes[index]) << 16;
    text += Alphabet[(group >> 18) & 63];
    text += Alphabet[(group >> 12) & 63];
  } else if (count - index == 2) {
    const uint32_t group = (uint32_t(bytes[index]) << 16) | (uint32_t(bytes[index + 1]) << 8);
    text += Alphabet[(group >> 18) & 63];
    text += Alphabet[(group >> 12) & 63];
    text += Alphabet[(group >> 6) & 63];
  }
  return text;
}

// Copies `text` to the caller's buffer.
int64_t deliver(const std::string &text, uint8_t *out, uint64_t capacity) {
  if (text.size() > capacity) {
    return TooSmall;
  }
  if (!text.empty()) {
    std::memcpy(out, text.data(), text.size());
  }
  return static_cast<int64_t>(text.size());
}

// An ECDSA P-256 private key from PEM, or null.
KeyPtr readKey(const uint8_t *pem, uint64_t length) {
  if (pem == nullptr || length == 0 || length > (1u << 20)) {
    return nullptr;
  }
  BioPtr bio(BIO_new_mem_buf(pem, static_cast<int>(length)));
  if (!bio) {
    return nullptr;
  }
  KeyPtr key(PEM_read_bio_PrivateKey(bio.get(), nullptr, nullptr, nullptr));
  if (!key || EVP_PKEY_get_base_id(key.get()) != EVP_PKEY_EC) {
    return nullptr;
  }
  char group[64] = {};
  size_t groupLength = 0;
  if (EVP_PKEY_get_utf8_string_param(
          key.get(), OSSL_PKEY_PARAM_GROUP_NAME, group, sizeof(group), &groupLength) != 1 ||
      std::strcmp(group, "prime256v1") != 0) {
    return nullptr;
  }
  return key;
}

// The 32 bytes of the public coordinate `name` (OSSL_PKEY_PARAM_EC_PUB_X or _Y) of a P-256 key.
bool coordinate(EVP_PKEY *key, const char *name, uint8_t *out) {
  BIGNUM *raw = nullptr;
  if (EVP_PKEY_get_bn_param(key, name, &raw) != 1) {
    return false;
  }
  NumberPtr number(raw);
  return BN_bn2binpad(number.get(), out, 32) == 32;
}

// The name list "a.example,b.example" split at commas; false when a name is empty or holds a byte that is not a letter,
// digit, dot, hyphen or an asterisk (a certificate name is never anything else, and nothing else may reach a request).
bool splitNames(const uint8_t *text, uint64_t length, std::vector<std::string> &names) {
  names.clear();
  if (text == nullptr || length == 0 || length > 65536) {
    return false;
  }
  std::string current;
  for (uint64_t index = 0; index <= length; ++index) {
    if (index == length || text[index] == ',') {
      if (current.empty() || current.size() > 253) {
        return false;
      }
      names.push_back(current);
      current.clear();
      continue;
    }
    const uint8_t byte = text[index];
    const bool allowed = (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
                         (byte >= '0' && byte <= '9') || byte == '.' || byte == '-' || byte == '*';
    if (!allowed) {
      return false;
    }
    current += static_cast<char>(byte);
  }
  return true;
}

// The leaf (first) certificate of a PEM chain, or null.
CertificatePtr readLeaf(const uint8_t *pem, uint64_t length) {
  if (pem == nullptr || length == 0 || length > (16u << 20)) {
    return nullptr;
  }
  BioPtr bio(BIO_new_mem_buf(pem, static_cast<int>(length)));
  if (!bio) {
    return nullptr;
  }
  return CertificatePtr(PEM_read_bio_X509(bio.get(), nullptr, nullptr, nullptr));
}

} // namespace

extern "C" {

// A new ECDSA P-256 private key as PKCS #8 PEM ("-----BEGIN PRIVATE KEY-----").
int64_t acme_key_new(uint8_t *out, uint64_t capacity) {
  KeyPtr key(EVP_EC_gen("P-256"));
  if (!key) {
    return OpenSslFailed;
  }
  BioPtr bio(BIO_new(BIO_s_mem()));
  if (!bio ||
      PEM_write_bio_PrivateKey(bio.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) != 1) {
    return OpenSslFailed;
  }
  char *data = nullptr;
  const long length = BIO_get_mem_data(bio.get(), &data);
  return deliver(std::string(data, static_cast<size_t>(length)), out, capacity);
}

// The public key of `key` as the JSON Web Key of RFC 7517 with its members in the order of RFC 7638 and no white space,
// which is also the text whose SHA-256 is the thumbprint.
int64_t acme_jwk(uint8_t *key, uint64_t keyLength, uint8_t *out, uint64_t capacity) {
  KeyPtr parsed = readKey(key, keyLength);
  if (!parsed) {
    return BadArgument;
  }
  uint8_t x[32];
  uint8_t y[32];
  if (!coordinate(parsed.get(), OSSL_PKEY_PARAM_EC_PUB_X, x) ||
      !coordinate(parsed.get(), OSSL_PKEY_PARAM_EC_PUB_Y, y)) {
    return OpenSslFailed;
  }
  const std::string text = "{\"crv\":\"P-256\",\"kty\":\"EC\",\"x\":\"" + base64url(x, sizeof(x)) +
                           "\",\"y\":\"" + base64url(y, sizeof(y)) + "\"}";
  return deliver(text, out, capacity);
}

// `data` as unpadded base64url.
int64_t acme_base64url(uint8_t *data, uint64_t length, uint8_t *out, uint64_t capacity) {
  if (data == nullptr && length != 0) {
    return BadArgument;
  }
  return deliver(base64url(data, static_cast<size_t>(length)), out, capacity);
}

// The SHA-256 of `data` as unpadded base64url (the JWK thumbprint of RFC 7638 when `data` is the JWK).
int64_t acme_sha256_base64url(uint8_t *data, uint64_t length, uint8_t *out, uint64_t capacity) {
  if (data == nullptr && length != 0) {
    return BadArgument;
  }
  uint8_t digest[EVP_MAX_MD_SIZE];
  unsigned int digestLength = 0;
  if (EVP_Digest(data, static_cast<size_t>(length), digest, &digestLength, EVP_sha256(), nullptr) !=
      1) {
    return OpenSslFailed;
  }
  return deliver(base64url(digest, digestLength), out, capacity);
}

// The ES256 signature (RFC 7518, section 3.4) of `data` with `key`: the 64 bytes r and s, as unpadded base64url.
int64_t acme_sign(uint8_t *key,
                  uint64_t keyLength,
                  uint8_t *data,
                  uint64_t length,
                  uint8_t *out,
                  uint64_t capacity) {
  KeyPtr parsed = readKey(key, keyLength);
  if (!parsed || (data == nullptr && length != 0)) {
    return BadArgument;
  }
  std::unique_ptr<EVP_MD_CTX, Deleter<EVP_MD_CTX, EVP_MD_CTX_free>> context(EVP_MD_CTX_new());
  if (!context ||
      EVP_DigestSignInit(context.get(), nullptr, EVP_sha256(), nullptr, parsed.get()) != 1) {
    return OpenSslFailed;
  }
  size_t derLength = 0;
  if (EVP_DigestSign(context.get(), nullptr, &derLength, data, static_cast<size_t>(length)) != 1) {
    return OpenSslFailed;
  }
  std::vector<uint8_t> der(derLength);
  if (EVP_DigestSign(context.get(), der.data(), &derLength, data, static_cast<size_t>(length)) !=
      1) {
    return OpenSslFailed;
  }
  const uint8_t *cursor = der.data();
  std::unique_ptr<ECDSA_SIG, Deleter<ECDSA_SIG, ECDSA_SIG_free>> signature(
      d2i_ECDSA_SIG(nullptr, &cursor, static_cast<long>(derLength)));
  if (!signature) {
    return OpenSslFailed;
  }
  const BIGNUM *r = nullptr;
  const BIGNUM *s = nullptr;
  ECDSA_SIG_get0(signature.get(), &r, &s);
  uint8_t raw[64];
  if (BN_bn2binpad(r, raw, 32) != 32 || BN_bn2binpad(s, raw + 32, 32) != 32) {
    return OpenSslFailed;
  }
  return deliver(base64url(raw, sizeof(raw)), out, capacity);
}

// A certificate signing request (PKCS #10) for `key`: the subject common name is the first of `names` (comma separated
// DNS names) and every name is a subjectAltName. Written as the unpadded base64url of its DER form, which is what the
// `finalize` request of RFC 8555 carries.
int64_t acme_csr(uint8_t *key,
                 uint64_t keyLength,
                 uint8_t *names,
                 uint64_t namesLength,
                 uint8_t *out,
                 uint64_t capacity) {
  KeyPtr parsed = readKey(key, keyLength);
  std::vector<std::string> list;
  if (!parsed || !splitNames(names, namesLength, list)) {
    return BadArgument;
  }
  std::unique_ptr<X509_REQ, Deleter<X509_REQ, X509_REQ_free>> request(X509_REQ_new());
  if (!request || X509_REQ_set_version(request.get(), X509_REQ_VERSION_1) != 1 ||
      X509_REQ_set_pubkey(request.get(), parsed.get()) != 1) {
    return OpenSslFailed;
  }
  // A common name is at most 64 bytes; a longer first name is left to the subjectAltName alone.
  if (list.front().size() <= 64) {
    X509_NAME *subject = X509_REQ_get_subject_name(request.get());
    if (X509_NAME_add_entry_by_txt(subject,
                                   "CN",
                                   MBSTRING_ASC,
                                   reinterpret_cast<const unsigned char *>(list.front().data()),
                                   static_cast<int>(list.front().size()),
                                   -1,
                                   0) != 1) {
      return OpenSslFailed;
    }
  }
  std::unique_ptr<GENERAL_NAMES, Deleter<GENERAL_NAMES, GENERAL_NAMES_free>> alternatives(
      sk_GENERAL_NAME_new_null());
  if (!alternatives) {
    return OpenSslFailed;
  }
  for (const std::string &name : list) {
    GENERAL_NAME *entry = GENERAL_NAME_new();
    ASN1_IA5STRING *text = ASN1_IA5STRING_new();
    if (entry == nullptr || text == nullptr ||
        ASN1_STRING_set(text, name.data(), static_cast<int>(name.size())) != 1) {
      GENERAL_NAME_free(entry);
      ASN1_IA5STRING_free(text);
      return OpenSslFailed;
    }
    GENERAL_NAME_set0_value(entry, GEN_DNS, text);
    if (sk_GENERAL_NAME_push(alternatives.get(), entry) == 0) {
      GENERAL_NAME_free(entry);
      return OpenSslFailed;
    }
  }
  X509_EXTENSION *extension = X509V3_EXT_i2d(NID_subject_alt_name, 0, alternatives.get());
  if (extension == nullptr) {
    return OpenSslFailed;
  }
  STACK_OF(X509_EXTENSION) *extensions = sk_X509_EXTENSION_new_null();
  if (extensions == nullptr || sk_X509_EXTENSION_push(extensions, extension) == 0) {
    X509_EXTENSION_free(extension);
    sk_X509_EXTENSION_free(extensions);
    return OpenSslFailed;
  }
  const int added = X509_REQ_add_extensions(request.get(), extensions);
  sk_X509_EXTENSION_pop_free(extensions, X509_EXTENSION_free);
  if (added != 1 || X509_REQ_sign(request.get(), parsed.get(), EVP_sha256()) <= 0) {
    return OpenSslFailed;
  }
  uint8_t *der = nullptr;
  const int derLength = i2d_X509_REQ(request.get(), &der);
  if (derLength <= 0) {
    return OpenSslFailed;
  }
  const std::string text = base64url(der, static_cast<size_t>(derLength));
  OPENSSL_free(der);
  return deliver(text, out, capacity);
}

// When the leaf certificate of the PEM chain becomes valid (`which` 0) or stops being valid (1), in seconds since the Unix
// epoch; a negative code when the text holds no certificate.
int64_t acme_certificate_time(uint8_t *pem, uint64_t length, int32_t which) {
  CertificatePtr certificate = readLeaf(pem, length);
  if (!certificate || (which != 0 && which != 1)) {
    return BadArgument;
  }
  const ASN1_TIME *moment =
      which == 0 ? X509_get0_notBefore(certificate.get()) : X509_get0_notAfter(certificate.get());
  std::unique_ptr<ASN1_TIME, Deleter<ASN1_TIME, ASN1_TIME_free>> epoch(ASN1_TIME_set(nullptr, 0));
  int days = 0;
  int seconds = 0;
  if (!epoch || ASN1_TIME_diff(&days, &seconds, epoch.get(), moment) != 1) {
    return OpenSslFailed;
  }
  return static_cast<int64_t>(days) * 86400 + seconds;
}

// 1 when the leaf certificate of the PEM chain is valid for every one of `names` (comma separated), 0 when it is not
// valid for one of them, a negative code when the text holds no certificate or a name is not usable.
int32_t
acme_certificate_covers(uint8_t *pem, uint64_t length, uint8_t *names, uint64_t namesLength) {
  CertificatePtr certificate = readLeaf(pem, length);
  std::vector<std::string> list;
  if (!certificate || !splitNames(names, namesLength, list)) {
    return static_cast<int32_t>(BadArgument);
  }
  for (const std::string &name : list) {
    if (X509_check_host(certificate.get(),
                        name.data(),
                        name.size(),
                        X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS,
                        nullptr) != 1) {
      return 0;
    }
  }
  return 1;
}

} // extern "C"
