// What net_shim.cpp and tls_shim.cpp share: the neutral error codes of /std/net (stdlib/std/net/net.prime), errno as a
// code, and waiting on a descriptor.
#pragma once

#include <poll.h>
#include <sys/socket.h>

#include <cerrno>
#include <cstdint>

namespace netshim {

inline constexpr int32_t TimeoutCode = -1;
inline constexpr int32_t ClosedCode = -2;
inline constexpr int32_t AgainCode = -3;
inline constexpr int32_t InterruptedCode = -4;
// TLS: the handshake failed (the peer did not speak TLS, offered nothing in common, or sent a bad message).
inline constexpr int32_t HandshakeFailedCode = -5;
// TLS: a certificate or key was rejected (not PEM, not usable, or the key does not belong to the certificate).
inline constexpr int32_t CertificateRejectedCode = -6;
// TLS: the program was linked without tls_shim.cpp, so there is no TLS (net_shim.cpp's stubs answer this).
inline constexpr int32_t TlsUnavailableCode = -7;
// A host name did not resolve to any address.
inline constexpr int32_t ResolveFailedCode = -8;
// TLS client: the server's certificate did not verify (unknown CA, expired, not valid for the use).
inline constexpr int32_t CertificateUntrustedCode = -9;
// TLS client: the server's certificate is not valid for the name that was asked for.
inline constexpr int32_t HostnameMismatchCode = -10;

// errno as a neutral code: the same on every platform for the cases callers act on, -100 - errno otherwise.
inline int32_t codeOf(int error) {
  switch (error) {
  case ETIMEDOUT:
    return TimeoutCode;
  case ECONNRESET:
  case EPIPE:
  case ENOTCONN:
  case ECONNABORTED:
    return ClosedCode;
  case EAGAIN:
#if EWOULDBLOCK != EAGAIN
  case EWOULDBLOCK:
#endif
    return AgainCode;
  case EINTR:
    return InterruptedCode;
  default:
    return -100 - error;
  }
}

// Writes to a socket whose peer has gone must fail with EPIPE, not raise SIGPIPE.
inline void noSigPipe(int fd) {
#ifdef SO_NOSIGPIPE
  int on = 1;
  setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#else
  (void)fd;
#endif
}

#ifdef MSG_NOSIGNAL
inline constexpr int SendFlags = MSG_NOSIGNAL;
#else
inline constexpr int SendFlags = 0;
#endif

// Waits until `fd` is ready for `events`: 0 when ready, else a negative code.
inline int32_t waitFor(int fd, short events, int32_t timeoutMs) {
  pollfd entry = {};
  entry.fd = fd;
  entry.events = events;
  const int ready = poll(&entry, 1, timeoutMs < 0 ? -1 : timeoutMs);
  if (ready < 0) {
    return codeOf(errno);
  }
  if (ready == 0) {
    return TimeoutCode;
  }
  return 0;
}

} // namespace netshim
