# `/std/net`

[← API Reference Index](../README.md)

**42** public symbols (11 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/net/WakePipe` | `struct` | `pure` | `effects(none)` |  |
| `/std/net/accept` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/againCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/close` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/closedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/connectHost` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/connectLoopback` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/interruptedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/listen` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/listenLoopback` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/localPort` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/poll` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/pollWatch` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/recv` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/recvInto` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/resolveFailedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/send` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/sendFrom` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/takeWakes` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/timeoutCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/tls/certificateRejectedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/tls/certificateUntrustedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/tls/handshakeFailedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/tls/hostnameMismatchCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/tls/tlsAccept` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsBegin` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsClientContext` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsClientContextFromFile` | `function` | `touches_world` | `effects(file_read, heap_alloc, net_io)` |  |
| `/std/net/tls/tlsClose` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsConnect` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsContext` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsContextFromFiles` | `function` | `touches_world` | `effects(file_read, heap_alloc, net_io)` |  |
| `/std/net/tls/tlsFreeContext` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsHandshake` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsPending` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsRecvInto` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsReplaceCertificate` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsSendFrom` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsSocket` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/tls/tlsUnavailableCode` | `function` | `pure` | `effects(none)` |  |
| `/std/net/wake` | `function` | `touches_world` | `effects(net_io)` |  |
| `/std/net/wakePipe` | `function` | `touches_world` | `effects(net_io)` |  |

## Structs

### `/std/net/WakePipe`

`struct` · `pure` · `effects(none)`

```prime
struct WakePipe
```

Source: [`stdlib/std/net/net.prime:182`](../../../stdlib/std/net/net.prime#L182)

## Functions & Methods

### `/std/net/accept`

`function` · `touches_world` · `effects(net_io)`

```prime
accept([i32] listener, [i32] timeoutMs) -> i32
```

Source: [`stdlib/std/net/net.prime:105`](../../../stdlib/std/net/net.prime#L105)

### `/std/net/againCode`

`function` · `pure` · `effects(none)`

```prime
againCode() -> i32
```

Source: [`stdlib/std/net/net.prime:75`](../../../stdlib/std/net/net.prime#L75)

### `/std/net/close`

`function` · `touches_world` · `effects(net_io)`

```prime
close([i32] socket) -> i32
```

Source: [`stdlib/std/net/net.prime:154`](../../../stdlib/std/net/net.prime#L154)

### `/std/net/closedCode`

`function` · `pure` · `effects(none)`

```prime
closedCode() -> i32
```

Source: [`stdlib/std/net/net.prime:69`](../../../stdlib/std/net/net.prime#L69)

### `/std/net/connectHost`

`function` · `touches_world` · `effects(net_io)`

```prime
connectHost([/std/collections/slice/ReadSlice__t938e9516a78205be] host, [i32] port, [i32] timeoutMs) -> i32
```

Source: [`stdlib/std/net/net.prime:175`](../../../stdlib/std/net/net.prime#L175)

### `/std/net/connectLoopback`

`function` · `touches_world` · `effects(net_io)`

```prime
connectLoopback([i32] port, [i32] timeoutMs) -> i32
```

Source: [`stdlib/std/net/net.prime:160`](../../../stdlib/std/net/net.prime#L160)

### `/std/net/interruptedCode`

`function` · `pure` · `effects(none)`

```prime
interruptedCode() -> i32
```

Source: [`stdlib/std/net/net.prime:81`](../../../stdlib/std/net/net.prime#L81)

### `/std/net/listen`

`function` · `touches_world` · `effects(net_io)`

```prime
listen([i32] port, [i32] backlog) -> i32
```

Source: [`stdlib/std/net/net.prime:87`](../../../stdlib/std/net/net.prime#L87)

### `/std/net/listenLoopback`

`function` · `touches_world` · `effects(net_io)`

```prime
listenLoopback([i32] port, [i32] backlog) -> i32
```

Source: [`stdlib/std/net/net.prime:93`](../../../stdlib/std/net/net.prime#L93)

### `/std/net/localPort`

`function` · `touches_world` · `effects(net_io)`

```prime
localPort([i32] socket) -> i32
```

Source: [`stdlib/std/net/net.prime:99`](../../../stdlib/std/net/net.prime#L99)

### `/std/net/poll`

`function` · `touches_world` · `effects(net_io)`

```prime
poll([Pointer<u8>] interest, [u64] length, [i32] timeoutMs) -> i32
```

Source: [`stdlib/std/net/net.prime:129`](../../../stdlib/std/net/net.prime#L129)

### `/std/net/pollWatch`

`function` · `touches_world` · `effects(net_io)`

```prime
pollWatch([/std/collections/slice/WriteSlice__t938e9516a78205be] interest, [i32] timeoutMs) -> i32
```

Source: [`stdlib/std/net/net.prime:148`](../../../stdlib/std/net/net.prime#L148)

### `/std/net/recv`

`function` · `touches_world` · `effects(net_io)`

```prime
recv([i32] socket, [Pointer<u8>] buffer, [u64] length, [i32] timeoutMs) -> i64
```

Source: [`stdlib/std/net/net.prime:112`](../../../stdlib/std/net/net.prime#L112)

### `/std/net/recvInto`

`function` · `touches_world` · `effects(net_io)`

```prime
recvInto([i32] socket, [/std/collections/slice/WriteSlice__t938e9516a78205be] buffer, [i32] timeoutMs) -> i64
```

Source: [`stdlib/std/net/net.prime:136`](../../../stdlib/std/net/net.prime#L136)

### `/std/net/resolveFailedCode`

`function` · `pure` · `effects(none)`

```prime
resolveFailedCode() -> i32
```

Source: [`stdlib/std/net/net.prime:166`](../../../stdlib/std/net/net.prime#L166)

### `/std/net/send`

`function` · `touches_world` · `effects(net_io)`

```prime
send([i32] socket, [Pointer<u8>] data, [u64] length, [i32] timeoutMs) -> i64
```

Source: [`stdlib/std/net/net.prime:119`](../../../stdlib/std/net/net.prime#L119)

### `/std/net/sendFrom`

`function` · `touches_world` · `effects(net_io)`

```prime
sendFrom([i32] socket, [/std/collections/slice/ReadSlice__t938e9516a78205be] data, [i32] timeoutMs) -> i64
```

Source: [`stdlib/std/net/net.prime:142`](../../../stdlib/std/net/net.prime#L142)

### `/std/net/takeWakes`

`function` · `touches_world` · `effects(net_io)`

```prime
takeWakes([i32] reader) -> void
```

Source: [`stdlib/std/net/net.prime:207`](../../../stdlib/std/net/net.prime#L207)

### `/std/net/timeoutCode`

`function` · `pure` · `effects(none)`

```prime
timeoutCode() -> i32
```

Source: [`stdlib/std/net/net.prime:63`](../../../stdlib/std/net/net.prime#L63)

### `/std/net/tls/certificateRejectedCode`

`function` · `pure` · `effects(none)`

```prime
certificateRejectedCode() -> i32
```

Source: [`stdlib/std/net/tls.prime:80`](../../../stdlib/std/net/tls.prime#L80)

### `/std/net/tls/certificateUntrustedCode`

`function` · `pure` · `effects(none)`

```prime
certificateUntrustedCode() -> i32
```

Source: [`stdlib/std/net/tls.prime:94`](../../../stdlib/std/net/tls.prime#L94)

### `/std/net/tls/handshakeFailedCode`

`function` · `pure` · `effects(none)`

```prime
handshakeFailedCode() -> i32
```

Source: [`stdlib/std/net/tls.prime:73`](../../../stdlib/std/net/tls.prime#L73)

### `/std/net/tls/hostnameMismatchCode`

`function` · `pure` · `effects(none)`

```prime
hostnameMismatchCode() -> i32
```

Source: [`stdlib/std/net/tls.prime:100`](../../../stdlib/std/net/tls.prime#L100)

### `/std/net/tls/tlsAccept`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsAccept([i32] context, [i32] socket, [i32] timeoutMs) -> i32
```

Source: [`stdlib/std/net/tls.prime:199`](../../../stdlib/std/net/tls.prime#L199)

### `/std/net/tls/tlsBegin`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsBegin([i32] context, [i32] socket) -> i32
```

Source: [`stdlib/std/net/tls.prime:182`](../../../stdlib/std/net/tls.prime#L182)

### `/std/net/tls/tlsClientContext`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsClientContext([/std/collections/slice/ReadSlice__t938e9516a78205be] authoritiesPem, [bool] systemRoots) -> i32
```

Source: [`stdlib/std/net/tls.prime:142`](../../../stdlib/std/net/tls.prime#L142)

### `/std/net/tls/tlsClientContextFromFile`

`function` · `touches_world` · `effects(file_read, heap_alloc, net_io)`

```prime
tlsClientContextFromFile([/std/text/String] authoritiesPath, [bool] systemRoots) -> i32
```

Source: [`stdlib/std/net/tls.prime:151`](../../../stdlib/std/net/tls.prime#L151)

### `/std/net/tls/tlsClose`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsClose([i32] connection) -> i32
```

Source: [`stdlib/std/net/tls.prime:232`](../../../stdlib/std/net/tls.prime#L232)

### `/std/net/tls/tlsConnect`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsConnect([i32] context, [i32] socket, [/std/collections/slice/ReadSlice__t938e9516a78205be] serverName, [i32] timeoutMs) -> i32
```

Source: [`stdlib/std/net/tls.prime:169`](../../../stdlib/std/net/tls.prime#L169)

### `/std/net/tls/tlsContext`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsContext([/std/collections/slice/ReadSlice__t938e9516a78205be] certificatePem, [/std/collections/slice/ReadSlice__t938e9516a78205be] keyPem) -> i32
```

Source: [`stdlib/std/net/tls.prime:108`](../../../stdlib/std/net/tls.prime#L108)

### `/std/net/tls/tlsContextFromFiles`

`function` · `touches_world` · `effects(file_read, heap_alloc, net_io)`

```prime
tlsContextFromFiles([/std/text/String] certificatePath, [/std/text/String] keyPath) -> i32
```

Source: [`stdlib/std/net/tls.prime:115`](../../../stdlib/std/net/tls.prime#L115)

### `/std/net/tls/tlsFreeContext`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsFreeContext([i32] context) -> i32
```

Source: [`stdlib/std/net/tls.prime:175`](../../../stdlib/std/net/tls.prime#L175)

### `/std/net/tls/tlsHandshake`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsHandshake([i32] connection, [i32] timeoutMs) -> i32
```

Source: [`stdlib/std/net/tls.prime:192`](../../../stdlib/std/net/tls.prime#L192)

### `/std/net/tls/tlsPending`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsPending([i32] connection) -> i32
```

Source: [`stdlib/std/net/tls.prime:220`](../../../stdlib/std/net/tls.prime#L220)

### `/std/net/tls/tlsRecvInto`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsRecvInto([i32] connection, [/std/collections/slice/WriteSlice__t938e9516a78205be] buffer, [i32] timeoutMs) -> i64
```

Source: [`stdlib/std/net/tls.prime:206`](../../../stdlib/std/net/tls.prime#L206)

### `/std/net/tls/tlsReplaceCertificate`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsReplaceCertificate([i32] context, [/std/collections/slice/ReadSlice__t938e9516a78205be] certificatePem, [/std/collections/slice/ReadSlice__t938e9516a78205be] keyPem) -> i32
```

Source: [`stdlib/std/net/tls.prime:132`](../../../stdlib/std/net/tls.prime#L132)

### `/std/net/tls/tlsSendFrom`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsSendFrom([i32] connection, [/std/collections/slice/ReadSlice__t938e9516a78205be] data, [i32] timeoutMs) -> i64
```

Source: [`stdlib/std/net/tls.prime:213`](../../../stdlib/std/net/tls.prime#L213)

### `/std/net/tls/tlsSocket`

`function` · `touches_world` · `effects(net_io)`

```prime
tlsSocket([i32] connection) -> i32
```

Source: [`stdlib/std/net/tls.prime:226`](../../../stdlib/std/net/tls.prime#L226)

### `/std/net/tls/tlsUnavailableCode`

`function` · `pure` · `effects(none)`

```prime
tlsUnavailableCode() -> i32
```

Source: [`stdlib/std/net/tls.prime:87`](../../../stdlib/std/net/tls.prime#L87)

### `/std/net/wake`

`function` · `touches_world` · `effects(net_io)`

```prime
wake([i32] writer) -> i32
```

Source: [`stdlib/std/net/net.prime:201`](../../../stdlib/std/net/net.prime#L201)

### `/std/net/wakePipe`

`function` · `touches_world` · `effects(net_io)`

```prime
wakePipe() -> /std/net/WakePipe
```

Source: [`stdlib/std/net/net.prime:189`](../../../stdlib/std/net/net.prime#L189)
