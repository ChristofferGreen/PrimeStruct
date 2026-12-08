// POSIX host side of /std/net (stdlib/std/net/net.prime), linked into an --emit=optexe program with --link-arg.
// TCP over IPv4, no globals but the atomic resolver a test may put in, so threads may call it at once as long as each
// descriptor has one user at a time (the wake pipe's write end is the exception: any thread may write it). It installs
// no signal handlers: /std/os (os_posix.cpp) installs SIGTERM and SIGINT without SA_RESTART, so a blocking poll returns
// EINTR here and the caller sees interruptedCode(). A host name is resolved on a helper thread that blocks every
// signal, so a lookup ends at its timeout and at the stop signal even though getaddrinfo itself does not.
#include "net_common.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <pthread.h>
#include <signal.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

extern "C" {
// A replacement for getaddrinfo in name lookups (tests only; see net_set_resolver_for_tests).
typedef int (*NetResolver)(const char *, const char *, const addrinfo *, addrinfo **);
}

namespace {

using namespace netshim;

int newSocket(int family = AF_INET) {
  const int fd = socket(family, SOCK_STREAM, 0);
  if (fd >= 0) {
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    noSigPipe(fd);
  }
  return fd;
}

sockaddr_in addressOf(int32_t port, uint32_t host) {
  sockaddr_in address = {};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<uint16_t>(port));
  address.sin_addr.s_addr = htonl(host);
  return address;
}

// A connected, blocking socket for `address`, waiting at most `timeoutMs` (negative waits forever), or a code.
int32_t connectTo(int family, const sockaddr *address, socklen_t length, int32_t timeoutMs) {
  const int fd = newSocket(family);
  if (fd < 0) {
    return codeOf(errno);
  }
  // Connect without blocking, wait up to the timeout, then put the socket back in blocking mode.
  const int flags = fcntl(fd, F_GETFL, 0);
  fcntl(fd, F_SETFL, flags | O_NONBLOCK);
  int32_t result = 0;
  if (connect(fd, address, length) != 0) {
    if (errno != EINPROGRESS) {
      result = codeOf(errno);
    } else {
      result = waitFor(fd, POLLOUT, timeoutMs);
      if (result == 0) {
        int error = 0;
        socklen_t errorLength = sizeof(error);
        getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &errorLength);
        result = error != 0 ? codeOf(error) : 0;
      }
    }
  }
  if (result != 0) {
    close(fd);
    return result;
  }
  fcntl(fd, F_SETFL, flags);
  return fd;
}

// The resolver net_connect_host uses for a name, getaddrinfo unless a test replaced it (net_set_resolver_for_tests).
std::atomic<NetResolver> resolverOverride{nullptr};

// One name lookup on a helper thread: getaddrinfo has no timeout and is not interrupted by a signal, so the caller
// waits on `ready` instead and may give up. Whoever lets go last (the caller or the helper) frees it.
struct Lookup {
  std::mutex mutex;
  int status = EAI_FAIL;
  addrinfo *found = nullptr;
  int ready[2] = {-1, -1};

  ~Lookup() {
    if (found != nullptr) {
      freeaddrinfo(found);
    }
    for (const int fd : ready) {
      if (fd >= 0) {
        close(fd);
      }
    }
  }
};

// Resolves `name` within `timeoutMs` (negative waits without a limit): 0 with the addresses in `found`, TimeoutCode
// when the resolver has not answered by then, InterruptedCode when a signal (the stop signal of /std/os) ends the
// wait, or ResolveFailedCode.
int32_t resolveWithin(const std::string &name,
                      const std::string &service,
                      int32_t timeoutMs,
                      addrinfo **found) {
  addrinfo hints = {};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  // An address literal needs no resolver.
  hints.ai_flags = AI_NUMERICHOST;
  if (getaddrinfo(name.c_str(), service.c_str(), &hints, found) == 0 && *found != nullptr) {
    return 0;
  }
  *found = nullptr;
  hints.ai_flags = 0;
  NetResolver resolver = resolverOverride.load();
  if (resolver == nullptr) {
    resolver = &getaddrinfo;
  }
  auto lookup = std::make_shared<Lookup>();
  if (pipe(lookup->ready) != 0) {
    return codeOf(errno);
  }
  for (const int fd : lookup->ready) {
    fcntl(fd, F_SETFD, FD_CLOEXEC);
  }
  // The helper takes no signals, so the stop signal reaches a thread that can act on it.
  sigset_t all;
  sigset_t previous;
  sigfillset(&all);
  pthread_sigmask(SIG_SETMASK, &all, &previous);
  try {
    std::thread([lookup, resolver, name, service, hints]() {
      addrinfo *result = nullptr;
      const int status = resolver(name.c_str(), service.c_str(), &hints, &result);
      {
        std::lock_guard<std::mutex> guard(lookup->mutex);
        lookup->status = status;
        lookup->found = result;
      }
      const uint8_t byte = 1;
      while (write(lookup->ready[1], &byte, 1) < 0 && errno == EINTR) {
      }
    }).detach();
  } catch (...) {
    pthread_sigmask(SIG_SETMASK, &previous, nullptr);
    return codeOf(EAGAIN);
  }
  pthread_sigmask(SIG_SETMASK, &previous, nullptr);
  const int32_t waited = waitFor(lookup->ready[0], POLLIN, timeoutMs);
  if (waited != 0) {
    return waited;
  }
  std::lock_guard<std::mutex> guard(lookup->mutex);
  if (lookup->status != 0 || lookup->found == nullptr) {
    return ResolveFailedCode;
  }
  *found = lookup->found;
  lookup->found = nullptr;
  return 0;
}

} // namespace

extern "C" {

int32_t net_listen(int32_t port, int32_t backlog, int32_t loopbackOnly) {
  if (port < 0 || port > 65535) {
    return -100 - EINVAL;
  }
  const int fd = newSocket();
  if (fd < 0) {
    return codeOf(errno);
  }
  int on = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
  const sockaddr_in address = addressOf(port, loopbackOnly != 0 ? INADDR_LOOPBACK : INADDR_ANY);
  if (bind(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0 ||
      listen(fd, backlog > 0 ? backlog : SOMAXCONN) != 0) {
    const int error = errno;
    close(fd);
    return codeOf(error);
  }
  return fd;
}

int32_t net_port(int32_t fd) {
  sockaddr_in address = {};
  socklen_t length = sizeof(address);
  if (getsockname(fd, reinterpret_cast<sockaddr *>(&address), &length) != 0) {
    return codeOf(errno);
  }
  return ntohs(address.sin_port);
}

int32_t net_accept(int32_t listener, int32_t timeoutMs) {
  const int32_t ready = waitFor(listener, POLLIN, timeoutMs);
  if (ready != 0) {
    return ready;
  }
  const int fd = accept(listener, nullptr, nullptr);
  if (fd < 0) {
    return codeOf(errno);
  }
  fcntl(fd, F_SETFD, FD_CLOEXEC);
  noSigPipe(fd);
  return fd;
}

int64_t net_recv(int32_t fd, uint8_t *buffer, uint64_t length, int32_t timeoutMs) {
  const int32_t ready = waitFor(fd, POLLIN, timeoutMs);
  if (ready != 0) {
    return ready;
  }
  const ssize_t count = recv(fd, buffer, length, 0);
  return count < 0 ? codeOf(errno) : count;
}

int64_t net_send(int32_t fd, uint8_t *data, uint64_t length, int32_t timeoutMs) {
  uint64_t sent = 0;
  while (sent < length) {
    const int32_t ready = waitFor(fd, POLLOUT, timeoutMs);
    if (ready != 0) {
      return sent > 0 ? static_cast<int64_t>(sent) : ready;
    }
    const ssize_t count = send(fd, data + sent, length - sent, SendFlags);
    if (count < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK) {
        continue;
      }
      const int32_t code = codeOf(errno);
      return sent > 0 && code == InterruptedCode ? static_cast<int64_t>(sent) : code;
    }
    sent += static_cast<uint64_t>(count);
  }
  return static_cast<int64_t>(sent);
}

// `interest` has one byte per descriptor: a nonzero byte at index fd waits for fd to become readable. On return each
// watched byte is 2 when its descriptor is ready (data, a pending connection, end of input or an error) and 1 when it
// is not. Returns how many are ready, or a negative code (TimeoutCode when none became ready in time).
int32_t net_poll(uint8_t *interest, uint64_t length, int32_t timeoutMs) {
  std::vector<pollfd> entries;
  for (uint64_t fd = 0; fd < length && fd <= INT32_MAX; ++fd) {
    if (interest[fd] != 0) {
      pollfd entry = {};
      entry.fd = static_cast<int>(fd);
      entry.events = POLLIN;
      entries.push_back(entry);
    }
  }
  const int ready =
      poll(entries.data(), static_cast<nfds_t>(entries.size()), timeoutMs < 0 ? -1 : timeoutMs);
  if (ready < 0) {
    return codeOf(errno);
  }
  for (const pollfd &entry : entries) {
    interest[entry.fd] = entry.revents != 0 ? 2 : 1;
  }
  return ready == 0 ? TimeoutCode : ready;
}

int32_t net_close(int32_t fd) { return close(fd) == 0 ? 0 : codeOf(errno); }

// A pipe that wakes the thread waiting in net_poll: it watches the read end, and another thread writes a byte to the
// write end. Both ends do not block. Returns the read end in the high 32 bits and the write end in the low 32, or a
// negative code.
// Replaces the resolver of name lookups (null restores getaddrinfo). For tests: a lookup that never answers needs no
// network. Lookups already running keep the resolver they started with.
void net_set_resolver_for_tests(NetResolver resolver) {
  resolverOverride.store(resolver);
}

int64_t net_wake_open(void) {
  int ends[2] = {-1, -1};
  if (pipe(ends) != 0) {
    return codeOf(errno);
  }
  for (const int fd : ends) {
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  }
  return (static_cast<int64_t>(ends[0]) << 32) | static_cast<int64_t>(ends[1]);
}

// Makes the read end of the pipe readable. A full pipe already holds a wake, so that is success too.
int32_t net_wake(int32_t writer) {
  const uint8_t byte = 1;
  for (;;) {
    if (write(writer, &byte, 1) == 1 || errno == EAGAIN || errno == EWOULDBLOCK) {
      return 0;
    }
    if (errno != EINTR) {
      return codeOf(errno);
    }
  }
}

// Empties the read end, so the next net_wake makes it readable again. Returns how many bytes it held.
int32_t net_wake_drain(int32_t reader) {
  uint8_t bytes[64];
  int32_t total = 0;
  for (;;) {
    const ssize_t count = read(reader, bytes, sizeof(bytes));
    if (count > 0) {
      total += static_cast<int32_t>(count);
    } else if (count == 0 || errno != EINTR) {
      return total;
    }
  }
}

int32_t net_connect(int32_t port, int32_t timeoutMs) {
  if (port <= 0 || port > 65535) {
    return -100 - EINVAL;
  }
  const sockaddr_in address = addressOf(port, INADDR_LOOPBACK);
  return connectTo(
      AF_INET, reinterpret_cast<const sockaddr *>(&address), sizeof(address), timeoutMs);
}

// A client connection to `host` (a name or an address literal) at `port`: the name is resolved on a helper thread
// within `timeoutMs`, and each address is tried in turn, IPv4 and IPv6, sharing the rest of that budget. Returns the
// socket, ResolveFailedCode when the name does not resolve, TimeoutCode when the resolver does not answer in time,
// InterruptedCode when a signal ends the wait, or the code of the last failed address.
int32_t net_connect_host(uint8_t *host, uint64_t hostLength, int32_t port, int32_t timeoutMs) {
  if (port <= 0 || port > 65535) {
    return -100 - EINVAL;
  }
  if (host == nullptr || hostLength == 0 || hostLength > 255) {
    return ResolveFailedCode;
  }
  const std::string name(reinterpret_cast<const char *>(host), static_cast<size_t>(hostLength));
  const std::string service = std::to_string(port);
  const auto end =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs < 0 ? 0 : timeoutMs);
  addrinfo *found = nullptr;
  const int32_t resolved = resolveWithin(name, service, timeoutMs, &found);
  if (resolved != 0) {
    return resolved;
  }
  int32_t result = ResolveFailedCode;
  for (const addrinfo *entry = found; entry != nullptr; entry = entry->ai_next) {
    int32_t left = -1;
    if (timeoutMs >= 0) {
      const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 end - std::chrono::steady_clock::now())
                                 .count();
      left = remaining <= 0 ? 0 : static_cast<int32_t>(remaining);
    }
    result = connectTo(entry->ai_family, entry->ai_addr, entry->ai_addrlen, left);
    if (result >= 0 || result == InterruptedCode) {
      break;
    }
  }
  freeaddrinfo(found);
  return result;
}
}

// ---- TLS stubs ----
// /std/http/server calls the tls_* host functions when `ServerConfig.tls` is set, so every program that imports it
// refers to them. These weak definitions let such a program link with net_shim.cpp alone, without OpenSSL; they answer
// TlsUnavailableCode (no context can be made, so the server never reaches the rest). Linking tls_shim.cpp as well
// replaces them with the real ones.
extern "C" {
#define PS_TLS_STUB __attribute__((weak))
PS_TLS_STUB int32_t tls_context_new(uint8_t *, uint64_t, uint8_t *, uint64_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int32_t tls_context_replace(int32_t, uint8_t *, uint64_t, uint8_t *, uint64_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int32_t tls_context_free(int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int32_t tls_begin(int32_t, int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int32_t tls_handshake(int32_t, int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int32_t tls_accept(int32_t, int32_t, int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int64_t tls_recv(int32_t, uint8_t *, uint64_t, int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int64_t tls_send(int32_t, uint8_t *, uint64_t, int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int32_t tls_pending(int32_t) {
  return 0;
}
PS_TLS_STUB int32_t tls_socket(int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int32_t tls_client_context_new(uint8_t *, uint64_t, int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int32_t tls_connect(int32_t, int32_t, uint8_t *, uint64_t, int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_TLS_STUB int32_t tls_close(int32_t) {
  return netshim::TlsUnavailableCode;
}
#undef PS_TLS_STUB
}

// ---- ACME stubs ----
// A program that imports /std/acme/manager (the web examples do, for their HTTPS mode) refers to the acme_* host functions
// even when it never asks for a certificate. These weak definitions let it link with net_shim.cpp alone, without OpenSSL;
// each answers a negative code, so a program that does ask for one gets the cryptography's failure. Linking acme_shim.cpp as
// well replaces them with the real ones.
extern "C" {
#define PS_ACME_STUB __attribute__((weak))
PS_ACME_STUB int64_t acme_key_new(uint8_t *, uint64_t) {
  return netshim::TlsUnavailableCode;
}
PS_ACME_STUB int64_t acme_jwk(uint8_t *, uint64_t, uint8_t *, uint64_t) {
  return netshim::TlsUnavailableCode;
}
PS_ACME_STUB int64_t acme_base64url(uint8_t *, uint64_t, uint8_t *, uint64_t) {
  return netshim::TlsUnavailableCode;
}
PS_ACME_STUB int64_t acme_sha256_base64url(uint8_t *, uint64_t, uint8_t *, uint64_t) {
  return netshim::TlsUnavailableCode;
}
PS_ACME_STUB int64_t acme_sign(uint8_t *, uint64_t, uint8_t *, uint64_t, uint8_t *, uint64_t) {
  return netshim::TlsUnavailableCode;
}
PS_ACME_STUB int64_t acme_csr(uint8_t *, uint64_t, uint8_t *, uint64_t, uint8_t *, uint64_t) {
  return netshim::TlsUnavailableCode;
}
PS_ACME_STUB int64_t acme_certificate_time(uint8_t *, uint64_t, int32_t) {
  return netshim::TlsUnavailableCode;
}
PS_ACME_STUB int32_t acme_certificate_covers(uint8_t *, uint64_t, uint8_t *, uint64_t) {
  return netshim::TlsUnavailableCode;
}
#undef PS_ACME_STUB
}
