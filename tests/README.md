# Apotheosis tests

Two kinds, split by where they can actually run.

## `psl/` — host unit tests (x64, seconds)

```bash
pwsh -File tests/psl/run-psl-tests.ps1
```

Builds and runs `psl-test.cpp` against `port/PublicSuffixLookup.h` with the host
compiler. The PSL algorithm is deliberately kept WebKit-free so its logic can be
verified here rather than through a 20-minute appx round trip to a Lumia. Includes
the canonical `checkPublicSuffix()` vectors published with the Public Suffix List.

Regenerate the rule tables when the upstream list moves:

```bash
python tools/gen-psl-table.py tools/public_suffix_list.dat
```

(omit the path to download the current list from publicsuffix.org)

## `media/` — host audio startup tests (x64, seconds)

```bash
g++ -std=c++17 -Wall -Wextra -Werror -I harness tests/media/test_audio_startup_state.cpp -o /tmp/test-audio-startup-state
/tmp/test-audio-startup-state
g++ -std=c++17 -Wall -Wextra -Werror -I harness tests/media/test_audio_generation.cpp -o /tmp/test-audio-generation
/tmp/test-audio-generation
```

Tests the WinRT-independent AudioGraph startup state machine: an output node and a
successful connection are both required before `Start`, connection failure is retryable,
and invalid/duplicate transitions cannot start an unconnected graph.

`test_audio_generation.cpp` covers cancellation races at the endpoint-probe,
graph-creation, and output-node-creation stages, plus format changes at each stage:
late graphs are disposed, stale work never starts, and the replacement generation
can still start normally.

## `shell/test_bookmark_store.cpp` — host local bookmark tests (x64, seconds)

```bash
g++ -std=c++14 -Wall -Wextra -Werror -I harness tests/shell/test_bookmark_store.cpp harness/BookmarkStore.cpp -o /tmp/test-bookmark-store
/tmp/test-bookmark-store
python3 tests/shell/check_bookmark_wiring.py
```

Exercises one-time legacy TSV import, stable IDs/revisions/tombstones, URL
duplicates, Unicode/control-character round trips, file/field bounds, corrupt
documents, account namespaces, and injected write/rename failures that must
preserve the previous document. The wiring check covers the WinRT integration
and confirms no production bookmark write still targets the legacy TSV. These
are local persistence tests only: they make no cloud-sync or device claims.

## `shell/test_update_policy.cpp` — host stable-update tests (x64, seconds)

```bash
g++ -std=c++14 -Wall -Wextra -Werror -I harness tests/shell/test_update_policy.cpp -o /tmp/test-update-policy
/tmp/test-update-policy tests/shell/fixtures/update
python3 tests/shell/check_update_wiring.py
```

Fixture JSON covers newer/older/equal stable releases, preview/beta and malformed
tag rejection, explicit `prerelease: false`, canonical repository URLs, nested
payload fields, and production wiring. These tests do not contact GitHub or prove
the installed app's live update dialog.

## `shell/test_user_agent_policy.cpp` — host UA policy tests (x64, seconds)

```bash
g++ -std=c++14 -Wall -Wextra -Werror -I port tests/shell/test_user_agent_policy.cpp -o /tmp/test-user-agent-policy
/tmp/test-user-agent-policy
python3 tests/shell/check_user_agent_wiring.py
```

Covers empty/custom/mobile/desktop precedence and repeated toggle sequences. The
wiring check keeps shell persistence, page-load UA, and download UA on the same
shared policy. These host tests do not prove what a remote site receives from an
installed Lumia build.

## `shell/test_history_store.cpp` — host timestamped history tests (x64, seconds)

```bash
g++ -std=c++14 -Wall -Wextra -Werror -I harness tests/shell/test_history_store.cpp harness/HistoryStore.cpp -o /tmp/test-history-store
/tmp/test-history-store
python3 tests/shell/check_history_wiring.py
```

Exercises newest-first same-URL revisits without duplicates or ID changes,
distinct visits, single stable-ID deletion preserving order, Unicode/control
round trips, one-time TSV migration, corrupt/oversized documents, and atomic
write failure preservation. These are local history tests only; no device,
private-browsing, account, or cloud-sync behavior is claimed.

## `shell/test_download_state.cpp` — host download retry tests (x64, seconds)

```bash
g++ -std=c++14 -Wall -Wextra -Werror -I harness tests/shell/test_download_state.cpp harness/DownloadState.cpp -o /tmp/test-download-state
/tmp/test-download-state
python3 tests/shell/check_download_wiring.py
```

Exercises Active/Completed/Failed transitions, same-ID retry, duplicate-active
suppression by URL or filename, stale callback rejection, persisted-ID
recovery, interrupted-download recovery, invalid inputs, and the record cap.
Wiring checks cover atomic JSON persistence, legacy migration, UI retry, the
synchronized download ABI, and partial-file preservation. Progress, cancellation
and Range resume remain follow-up work; no device transfer is claimed.

## `shell/test_upload_staging_policy.cpp` — host upload staging tests (x64, seconds)

```bash
g++ -std=c++14 -Wall -Wextra -Werror -I harness tests/shell/test_upload_staging_policy.cpp -o /tmp/test-upload-staging
/tmp/test-upload-staging
python3 tests/shell/check_upload_staging_wiring.py
```

Covers all-success, partial-failure, all-failure, cancellation, selection order,
count/byte bounds, ready-file retention, dispatched-file grace periods, and
session invalidation. Wiring checks cover all-or-error submission, explicit
errors, cleanup, orphan sweep bounds, and engine-consumption marking. Real
picker, filesystem, and upload behavior still requires device validation.

## `uibridge/` — host callback re-entry tests (x64, seconds)

```bash
g++ -std=c++17 -Wall -Wextra -Werror -pthread -I tests/uibridge/fakes -I port tests/uibridge/test_callback_reentry.cpp port/PortUIBridge.cpp -o /tmp/test-uibridge-callback-reentry
timeout 15s /tmp/test-uibridge-callback-reentry
```

Compiles the real `port/PortUIBridge.cpp` against small host fakes. Fake select and
file clients synchronously re-enter `enqueueAlert()`/`takeNextUIRequest()` from
`valueChanged`, `chooseFiles`, cancel, stale, overflow, and teardown callbacks. A
watchdog turns a regression into a deadlock with a failing exit instead of a hung
CI job. These tests do not measure device event dispatch or UI latency.

## `gpu/` — host GPU-present fallback tests (x64, seconds)

```bash
g++ -std=c++17 -Wall -Wextra -Werror -I port tests/gpu/test_present_fallback.cpp -o /tmp/test-gpu-present-fallback
/tmp/test-gpu-present-fallback
python3 tests/gpu/check_present_wiring.py
```

The portable `port/GpuPresentFallback.h` policy is exercised with fake GL
make-current, paint-error, and swap failures. Tests verify the checked error,
complete RGBA software fallback in the same call, host GPU-to-software display
switch, no per-frame GL retry storm, and re-arming only after explicit context
recovery. The wiring check keeps both C ABI headers synchronized and prevents the
host from inferring the display surface from a stale queued GPU mode. Real
ANGLE/SwapChainPanel behavior still requires the Lumia device tests.

## `jit/` — ARM32 DataIC patch guards (host, seconds)

```bash
python3 tests/jit/check_arm32_dataic_registers.py
```

Checks that the pinned WebKit patch moves `GetByVal::profileGPR` off the ARM32
handler register, includes `handlerGPR` in the no-overlap assertion, and
rematerializes metadata on the fast resume and after the out-of-line slow thunk
in both `get_by_val` and `in_by_val`. This is a structural guard for the
source-level corruption fix; it does not replace the full ARM32 build or device
crash validation.

## `web-platform/` — device browser tests (real device, manual)

```bash
python tests/web-platform/server.py
```

Then open `http://<build-host-lan-ip>:8099/` **on the Lumia**. Every check runs
in-page and prints PASS/FAIL in large type, because the device browser has no
console and no devtools — a result that is not on screen does not exist.

A second listener (default port 8100) is the other origin for SOP / SameSite
checks. SameSite across *sites* needs two hostnames (`?alt=host:port`); two
localhost ports are the same site, and those checks SKIP.

Open `/pages/jit-dataic.html` with JIT mode 2 after a cold start to exercise
the ARM32 `get_by_val` / `in_by_val` slow paths and handler-chain churn. A PASS
is useful regression evidence, but it does not prove the apple.com crash is
fixed; retain device crash logs if that site still fails.

### 0.1.9 — network correctness

DOM/HTTP cookie unification, HttpOnly, public-suffix rejection of `Domain=.com`,
`Set-Cookie` on a 302, redirect chains, slow and truncated responses, CSP (header
policy and `<meta>` policy: nonce, sha256, `'self'`, `img-src`, `connect-src`),
`<input type=file>` multipart upload, fragment navigation vs. reload,
`pushState`/`replaceState`/back-forward, and JS dialogs.

### 0.2.0 — Web Platform baseline

Open `/pages/platform.html` for presence probes, then the per-subsystem suites:

| Page | What it checks |
| --- | --- |
| `/pages/iframe/` | subframe create/load/postMessage/SOP/sandbox/CSP/remove |
| `/pages/cookies-samesite.html` | Strict / Lax / None+Secure / unspecified |
| `/pages/storage.html` | localStorage / sessionStorage |
| `/pages/indexeddb.html` | object store CRUD, 1 MB value |
| `/pages/websocket.html` | WS echo, binary, close, handshake Cookie |
| `/pages/new-window.html` | `window.open` / `target=_blank` (shell tab) |
| `/pages/crypto.html` | SHA / HMAC / PBKDF2 / AES-GCM test vectors |

The suite is validated against a known-correct browser (all automatic checks pass
on desktop Chromium), so a FAIL on device means the port is wrong, not the test.

Notes:

- Reach the server by LAN IP, not `localhost` — the device is a different machine.
- Reaching it by bare IP makes the `Domain=` sharing check SKIP: an IP address has
  no public suffix, so there is nothing meaningful to assert.
- Cookie / localStorage / IndexedDB persistence needs the browser fully closed and
  reopened; the snapshot is written on suspend, so backgrounding alone is not the
  test.
- `wss://` and `SameSite=None; Secure` over HTTPS are NOT RUN until a local CA is
  installed on the device.
