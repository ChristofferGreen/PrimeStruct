# `/std/acme`

[← API Reference Index](../README.md)

**44** public symbols (17 `pure`).

## Summary

| Symbol | Kind | Purity | Effects | Summary |
| --- | --- | --- | --- | --- |
| `/std/acme/AcmeAuthorization` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/acme/AcmeCertificate` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/acme/AcmeClient` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/acme/AcmeConfig` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/acme/AcmeOrder` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/acme/AcmeRenewal` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/acme/UrlParts` | `struct` | `touches_world` | `effects(none)` |  |
| `/std/acme/acmeAccountFailedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeCertificateInvalidCode` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeChallengeFailedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeCryptoFailedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeDirectoryFailedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeNonceRetries` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeOrderFailedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeStateErrorCode` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeTermsNotAgreedCode` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeTimeoutCode` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acmeUserAgent` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acme_backoff_ms` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acme_base64url_of` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/acme/acme_certificate_covers_names` | `function` | `touches_world` | `effects(none)` |  |
| `/std/acme/acme_certificate_seconds` | `function` | `touches_world` | `effects(none)` |  |
| `/std/acme/acme_challenge_folder` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/acme/acme_config` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/acme/acme_context` | `function` | `touches_world` | `effects(file_read, file_write, heap_alloc, net_io)` |  |
| `/std/acme/acme_csr_of` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/acme/acme_generate_key` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/acme/acme_jwk_of` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/acme/acme_load` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/acme/acme_order` | `function` | `touches_world` | `effects(file_read, file_write, heap_alloc, net_io)` |  |
| `/std/acme/acme_production_directory` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acme_renew_if_due` | `function` | `touches_world` | `effects(file_read, file_write, heap_alloc, net_io)` |  |
| `/std/acme/acme_renew_loop` | `function` | `touches_world` | `effects(file_read, file_write, heap_alloc, net_io)` |  |
| `/std/acme/acme_renewal_seconds` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acme_sign_es256` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/acme/acme_staging_directory` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/acme_thumbprint_of` | `function` | `touches_world` | `effects(heap_alloc)` |  |
| `/std/acme/challenge_answer` | `function` | `touches_world` | `effects(file_read, heap_alloc)` |  |
| `/std/acme/challenge_prefix` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/challenge_publish` | `function` | `touches_world` | `effects(file_read, file_write, heap_alloc)` |  |
| `/std/acme/challenge_serve_once` | `function` | `touches_world` | `effects(file_read, heap_alloc, net_io)` |  |
| `/std/acme/challenge_token_valid` | `function` | `pure` | `effects(none)` |  |
| `/std/acme/challenge_withdraw` | `function` | `touches_world` | `effects(file_read, file_write, heap_alloc)` |  |
| `/std/acme/split_https_url` | `function` | `touches_world` | `effects(heap_alloc)` |  |

## Structs

### `/std/acme/AcmeAuthorization`

`struct` · `touches_world` · `effects(none)`

```prime
struct AcmeAuthorization
```

Source: [`stdlib/std/acme/client.prime:140`](../../../stdlib/std/acme/client.prime#L140)

### `/std/acme/AcmeCertificate`

`struct` · `touches_world` · `effects(none)`

```prime
struct AcmeCertificate
```

Source: [`stdlib/std/acme/manager.prime:83`](../../../stdlib/std/acme/manager.prime#L83)

### `/std/acme/AcmeClient`

`struct` · `touches_world` · `effects(none)`

```prime
struct AcmeClient
```

| Field | Type / Default |
| --- | --- |
| `nonce` | `[/std/text/String, mut] {String{}}` |

Source: [`stdlib/std/acme/client.prime:180`](../../../stdlib/std/acme/client.prime#L180)

### `/std/acme/AcmeConfig`

`struct` · `touches_world` · `effects(none)`

```prime
struct AcmeConfig
```

Source: [`stdlib/std/acme/manager.prime:41`](../../../stdlib/std/acme/manager.prime#L41)

### `/std/acme/AcmeOrder`

`struct` · `touches_world` · `effects(none)`

```prime
struct AcmeOrder
```

Source: [`stdlib/std/acme/client.prime:130`](../../../stdlib/std/acme/client.prime#L130)

### `/std/acme/AcmeRenewal`

`struct` · `touches_world` · `effects(none)`

```prime
struct AcmeRenewal
```

Source: [`stdlib/std/acme/manager.prime:98`](../../../stdlib/std/acme/manager.prime#L98)

### `/std/acme/UrlParts`

`struct` · `touches_world` · `effects(none)`

```prime
struct UrlParts
```

Source: [`stdlib/std/acme/client.prime:90`](../../../stdlib/std/acme/client.prime#L90)

## Functions & Methods

### `/std/acme/acmeAccountFailedCode`

`function` · `pure` · `effects(none)`

```prime
acmeAccountFailedCode() -> i32
```

Source: [`stdlib/std/acme/client.prime:29`](../../../stdlib/std/acme/client.prime#L29)

### `/std/acme/acmeCertificateInvalidCode`

`function` · `pure` · `effects(none)`

```prime
acmeCertificateInvalidCode() -> i32
```

Source: [`stdlib/std/acme/client.prime:66`](../../../stdlib/std/acme/client.prime#L66)

### `/std/acme/acmeChallengeFailedCode`

`function` · `pure` · `effects(none)`

```prime
acmeChallengeFailedCode() -> i32
```

Source: [`stdlib/std/acme/client.prime:41`](../../../stdlib/std/acme/client.prime#L41)

### `/std/acme/acmeCryptoFailedCode`

`function` · `pure` · `effects(none)`

```prime
acmeCryptoFailedCode() -> i32
```

Source: [`stdlib/std/acme/client.prime:72`](../../../stdlib/std/acme/client.prime#L72)

### `/std/acme/acmeDirectoryFailedCode`

`function` · `pure` · `effects(none)`

```prime
acmeDirectoryFailedCode() -> i32
```

Source: [`stdlib/std/acme/client.prime:23`](../../../stdlib/std/acme/client.prime#L23)

### `/std/acme/acmeNonceRetries`

`function` · `pure` · `effects(none)`

```prime
acmeNonceRetries() -> i32
```

Source: [`stdlib/std/acme/client.prime:84`](../../../stdlib/std/acme/client.prime#L84)

### `/std/acme/acmeOrderFailedCode`

`function` · `pure` · `effects(none)`

```prime
acmeOrderFailedCode() -> i32
```

Source: [`stdlib/std/acme/client.prime:35`](../../../stdlib/std/acme/client.prime#L35)

### `/std/acme/acmeStateErrorCode`

`function` · `pure` · `effects(none)`

```prime
acmeStateErrorCode() -> i32
```

Source: [`stdlib/std/acme/client.prime:59`](../../../stdlib/std/acme/client.prime#L59)

### `/std/acme/acmeTermsNotAgreedCode`

`function` · `pure` · `effects(none)`

```prime
acmeTermsNotAgreedCode() -> i32
```

Source: [`stdlib/std/acme/client.prime:53`](../../../stdlib/std/acme/client.prime#L53)

### `/std/acme/acmeTimeoutCode`

`function` · `pure` · `effects(none)`

```prime
acmeTimeoutCode() -> i32
```

Source: [`stdlib/std/acme/client.prime:47`](../../../stdlib/std/acme/client.prime#L47)

### `/std/acme/acmeUserAgent`

`function` · `pure` · `effects(none)`

```prime
acmeUserAgent() -> string
```

Source: [`stdlib/std/acme/client.prime:78`](../../../stdlib/std/acme/client.prime#L78)

### `/std/acme/acme_backoff_ms`

`function` · `pure` · `effects(none)`

```prime
acme_backoff_ms([i32] failures) -> i32
```

Source: [`stdlib/std/acme/manager.prime:145`](../../../stdlib/std/acme/manager.prime#L145)

### `/std/acme/acme_base64url_of`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
acme_base64url_of([/std/text/view/StringView] data) -> /std/text/String
```

Source: [`stdlib/std/acme/crypto.prime:81`](../../../stdlib/std/acme/crypto.prime#L81)

### `/std/acme/acme_certificate_covers_names`

`function` · `touches_world` · `effects(none)`

```prime
acme_certificate_covers_names([/std/text/view/StringView] chainPem, [/std/text/view/StringView] names) -> bool
```

Source: [`stdlib/std/acme/crypto.prime:128`](../../../stdlib/std/acme/crypto.prime#L128)

### `/std/acme/acme_certificate_seconds`

`function` · `touches_world` · `effects(none)`

```prime
acme_certificate_seconds([/std/text/view/StringView] chainPem, [i32] which) -> i64
```

Source: [`stdlib/std/acme/crypto.prime:122`](../../../stdlib/std/acme/crypto.prime#L122)

### `/std/acme/acme_challenge_folder`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
acme_challenge_folder([/std/acme/AcmeConfig] config) -> /std/text/String
```

Source: [`stdlib/std/acme/manager.prime:128`](../../../stdlib/std/acme/manager.prime#L128)

### `/std/acme/acme_config`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
acme_config([/std/text/view/StringView] domains, [/std/text/view/StringView] contact, [/std/text/view/StringView] stateFolder) -> /std/acme/AcmeConfig
```

Source: [`stdlib/std/acme/manager.prime:73`](../../../stdlib/std/acme/manager.prime#L73)

### `/std/acme/acme_context`

`function` · `touches_world` · `effects(file_read, file_write, heap_alloc, net_io)`

```prime
acme_context([/std/acme/AcmeConfig] config) -> i32
```

Source: [`stdlib/std/acme/manager.prime:433`](../../../stdlib/std/acme/manager.prime#L433)

### `/std/acme/acme_csr_of`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
acme_csr_of([/std/text/view/StringView] keyPem, [/std/text/view/StringView] names) -> /std/text/String
```

Source: [`stdlib/std/acme/crypto.prime:112`](../../../stdlib/std/acme/crypto.prime#L112)

### `/std/acme/acme_generate_key`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
acme_generate_key() -> /std/text/String
```

Source: [`stdlib/std/acme/crypto.prime:62`](../../../stdlib/std/acme/crypto.prime#L62)

### `/std/acme/acme_jwk_of`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
acme_jwk_of([/std/text/view/StringView] keyPem) -> /std/text/String
```

Source: [`stdlib/std/acme/crypto.prime:72`](../../../stdlib/std/acme/crypto.prime#L72)

### `/std/acme/acme_load`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
acme_load([/std/acme/AcmeConfig] config) -> /std/acme/AcmeCertificate
```

Source: [`stdlib/std/acme/manager.prime:320`](../../../stdlib/std/acme/manager.prime#L320)

### `/std/acme/acme_order`

`function` · `touches_world` · `effects(file_read, file_write, heap_alloc, net_io)`

```prime
acme_order([/std/acme/AcmeConfig] config) -> /std/acme/AcmeCertificate
```

Source: [`stdlib/std/acme/manager.prime:337`](../../../stdlib/std/acme/manager.prime#L337)

### `/std/acme/acme_production_directory`

`function` · `pure` · `effects(none)`

```prime
acme_production_directory() -> string
```

Source: [`stdlib/std/acme/manager.prime:35`](../../../stdlib/std/acme/manager.prime#L35)

### `/std/acme/acme_renew_if_due`

`function` · `touches_world` · `effects(file_read, file_write, heap_alloc, net_io)`

```prime
acme_renew_if_due([/std/acme/AcmeConfig] config, [i32] context, [i64] nowSeconds) -> /std/acme/AcmeRenewal
```

Source: [`stdlib/std/acme/manager.prime:457`](../../../stdlib/std/acme/manager.prime#L457)

### `/std/acme/acme_renew_loop`

`function` · `touches_world` · `effects(file_read, file_write, heap_alloc, net_io)`

```prime
acme_renew_loop([/std/acme/AcmeConfig] config, [i32] context) -> void
```

Source: [`stdlib/std/acme/manager.prime:487`](../../../stdlib/std/acme/manager.prime#L487)

### `/std/acme/acme_renewal_seconds`

`function` · `pure` · `effects(none)`

```prime
acme_renewal_seconds([i64] notBefore, [i64] notAfter) -> i64
```

Source: [`stdlib/std/acme/manager.prime:138`](../../../stdlib/std/acme/manager.prime#L138)

### `/std/acme/acme_sign_es256`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
acme_sign_es256([/std/text/view/StringView] keyPem, [/std/text/view/StringView] data) -> /std/text/String
```

Source: [`stdlib/std/acme/crypto.prime:100`](../../../stdlib/std/acme/crypto.prime#L100)

### `/std/acme/acme_staging_directory`

`function` · `pure` · `effects(none)`

```prime
acme_staging_directory() -> string
```

Source: [`stdlib/std/acme/manager.prime:29`](../../../stdlib/std/acme/manager.prime#L29)

### `/std/acme/acme_thumbprint_of`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
acme_thumbprint_of([/std/text/view/StringView] jwk) -> /std/text/String
```

Source: [`stdlib/std/acme/crypto.prime:91`](../../../stdlib/std/acme/crypto.prime#L91)

### `/std/acme/challenge_answer`

`function` · `touches_world` · `effects(file_read, heap_alloc)`

```prime
challenge_answer([/std/text/view/StringView] folder, [/std/text/view/StringView] target) -> /std/text/String
```

Source: [`stdlib/std/acme/challenge.prime:81`](../../../stdlib/std/acme/challenge.prime#L81)

### `/std/acme/challenge_prefix`

`function` · `pure` · `effects(none)`

```prime
challenge_prefix() -> string
```

Source: [`stdlib/std/acme/challenge.prime:18`](../../../stdlib/std/acme/challenge.prime#L18)

### `/std/acme/challenge_publish`

`function` · `touches_world` · `effects(file_read, file_write, heap_alloc)`

```prime
challenge_publish([/std/text/view/StringView] folder, [/std/text/view/StringView] token, [/std/text/view/StringView] keyAuthorization) -> i32
```

Source: [`stdlib/std/acme/challenge.prime:55`](../../../stdlib/std/acme/challenge.prime#L55)

### `/std/acme/challenge_serve_once`

`function` · `touches_world` · `effects(file_read, heap_alloc, net_io)`

```prime
challenge_serve_once([i32] listener, [/std/text/view/StringView] folder, [i32] waitMs) -> i32
```

Source: [`stdlib/std/acme/challenge.prime:116`](../../../stdlib/std/acme/challenge.prime#L116)

### `/std/acme/challenge_token_valid`

`function` · `pure` · `effects(none)`

```prime
challenge_token_valid([/std/text/view/StringView] token) -> bool
```

Source: [`stdlib/std/acme/challenge.prime:25`](../../../stdlib/std/acme/challenge.prime#L25)

### `/std/acme/challenge_withdraw`

`function` · `touches_world` · `effects(file_read, file_write, heap_alloc)`

```prime
challenge_withdraw([/std/text/view/StringView] folder, [/std/text/view/StringView] token) -> i32
```

Source: [`stdlib/std/acme/challenge.prime:69`](../../../stdlib/std/acme/challenge.prime#L69)

### `/std/acme/split_https_url`

`function` · `touches_world` · `effects(heap_alloc)`

```prime
split_https_url([/std/text/view/StringView] url) -> /std/acme/UrlParts
```

Source: [`stdlib/std/acme/client.prime:101`](../../../stdlib/std/acme/client.prime#L101)
