# P2.0 Network Stack Audit

Date: 2026-12-24  
Scope: static audit of the current `dev/apotheosis-mobilecore-preview` branch. No Lumia execution and no proven libcurl upstream defect.

## Provenance findings

- CI pins WebKit `5220e80b97a253c60ed899361654142ab5021998` and vcpkg `f49ff4268a1b0c6e7033d414944391841dbc0fc7`.
- The pinned vcpkg port describes curl 8.23.0 and OpenSSL 3.6.5, but CI installs only `x64-windows` packages.
- ARM `libcurl.dll`, `libssl-3-arm.dll`, and `libcrypto-3-arm.dll` are extracted from the hash-published `Harness_0.8.0.6_ARM.appx`; ARM import libraries are synthesized from those DLLs while headers come from x64 vcpkg.
- Therefore the shipped ARM curl/OpenSSL version, feature mask, ALPN/TLS support, compression, and ABI compatibility are not established by the current build.
- `apotheosis-runtime.py` does not extract `nghttp2.dll`. `Harness.vcxproj` packages it only when present. The reference AppX does not contain it, so HTTP/2 must not be claimed.

## Confirmed defects and gaps

1. **Cross-origin redirect credentials:** `wk-winuwp.patch` clears Authorization/Origin on an origin change, but the redirect completion still applies the original `d->m_user`/`d->m_password` to the new `CurlRequest`. A redirect from `https://user:pass@a.example` to `b.example` can leak Basic credentials.
2. **Diagnostic redaction:** `WebCorePortRecordNetError` stores the full failing URL, `perfSetUrl` stores full navigation URLs, and `MainPage.xaml.cpp` writes them to stage/memory logs. Query strings and userinfo must be removed before logging.
3. **Private isolation:** DOM, HTTP, and WebSocket paths share `defaultPortStorageSession`; there is no private/incognito storage session. Do not advertise private cookie/storage isolation.
4. **Suspend persistence:** the UI completes the suspending deferral after two seconds even if the queued engine flush has not run, so cookie/storage state can be lost.
5. **Dependency closure:** CI does not verify network DLL imports, curl features, or `nghttp2` dependency closure.

## Existing implementation to preserve

- Asynchronous ResourceHandle to CurlRequest bridge with worker callbacks marshaled to the main thread.
- Cancellation flags, client clearing, terminal resource release, and redirect policy cancellation.
- Strict TLS verification with packaged CA blob; no blanket verification disable found in normal page/WebSocket paths.
- Cookie jar, SameSite handling, Public Suffix List injection, redirects, and one bounded transport retry.
- Opt-in DNS/connect/TLS/TTFB/HTTP-version waterfall, although it lacks full CURLcode/system-error correlation and redaction.

## Known compatibility gaps

- Synchronous XHR/load is explicitly unimplemented.
- HTTP 401/407 challenge UI is omitted.
- UWP system proxy/PAC integration is not implemented; proxy behavior is upstream/environment-driven.
- Downloads use a separate synchronous `curl_easy_perform` on the engine thread with a 120-second timeout and no cancellation handle.
- Fast-response/slow-consumer queued-byte bounds and WebSocket fragmentation bounds require stress testing.

## Next actions

1. Add ARM runtime provenance: curl/OpenSSL version and features, DLL hashes/imports, and `nghttp2` closure. Do this before changing curl versions.
2. Add redirect-credential and log-redaction regressions first.
3. Build a local fixture server covering IPv4/IPv6, redirects, TLS trust failures, compression, chunked/SSE, POST/upload, cookies, WebSocket, cancellation, and reconnect.
4. Measure cancellation/backpressure/memory before changing buffering.
5. Track private isolation, synchronous XHR/auth, proxy integration, downloads, and suspend flush as explicit gaps rather than curl bugs.

## Isolated security fix branch

`fix/p2-network-security` implements the first two regression fixes without changing libcurl versions:

- Cross-origin redirects no longer reapply the original URL's Basic credentials.
- Network, performance, stage, and memory logs keep only the URL host/authority, excluding userinfo, query strings, and fragments.
- Host tests cover URL redaction cases and structurally verify the redirect credential guard.

ARM32 build/sign/preview and device redirect tests remain pending until this branch is integrated after the P0 baseline.

## Runtime provenance branch

`fix/p2-network-provenance` records the source AppX hash, every restored network DLL hash, PE machine type, import list, and explicit `nghttp2` presence in `network-runtime-provenance.json`. The file is packaged with the preview and covered by `SHA256SUMS.txt`. This makes the actual ARM bytes auditable without claiming unverified curl features.
