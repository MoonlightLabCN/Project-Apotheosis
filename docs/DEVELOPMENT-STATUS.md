# Apotheosis Development Status

Last updated: 2026-12-24 (Asia/Shanghai)

## Goal and source of truth

- Execute [`DEVELOPMENT-SPEC.md`](DEVELOPMENT-SPEC.md) against `MoonlightLabCN/Project-Apotheosis`.
- Default development branch for this work: `dev/apotheosis-mobilecore-preview`.
- Final integration target: `media-mf`; do not auto-merge.
- Device validation target: Lumia 950 / 950 XL, Windows 10 Mobile 15254, ARM32.

## Verified starting point

- GitHub CLI authenticated as `Jimmyxiao2009` with `repo` and `workflow` scopes.
- `media-mf` was clean at `6b95283d4ced21a9d2cd32c23e714d3c7faa5646`.
- The experiment branch is a direct descendant of that baseline and its full ARM32 workflow succeeded twice.
- Latest successful experiment full build: [run 46215429430](https://github.com/MoonlightLabCN/Project-Apotheosis/actions/runs/46215429430), commit `ed27a54ba53c68d1bcc7429e6d06440fe576fc6c`.
- Development branch created from `media-mf`; experiment baseline integrated in merge commit `7332b35`.
- Patch-file whitespace policy committed as `c3cec4ec2b43ecbe95dba812b9d4e2048b82c620`; branch pushed.
- Current manifest version after integration was `0.8.0.8`; P0 bumps it to `0.9.0.1`, above the observed `0.9.0.0` UX backup.

## Task ledger

| ID | Status | Evidence / next action |
|---|---|---|
| P0 audit | Complete | Auth, branches, history, PRs, issues, releases, docs, successful experiment, clean-build path, signing, packaging, cache, and publish paths inspected. |
| P0 branch | Implemented | `dev/apotheosis-mobilecore-preview` exists and tracks the same-named remote branch. |
| P0 CI/CD | Verified | Full workflow targets the dev branch, supports dispatch, reuses exact-key complete caches, verifies patched sources and ARM32 payloads, supports persistent/test signing, and publishes immutable prereleases. Final run `51422491269` passed build and publish in 6m25s using the saved WebKit cache. |
| P0 preview verifier | Implemented on isolated branch | `tools/verify-preview` independently checks downloaded preview checksums, ARM AppX identity/version/publisher, certificate hash, build metadata, signing type, and absence of private signing files. Unit tests cover valid, tampered, wrong-architecture, and PFX cases. |
| P0 preview signing label | Implemented on isolated branch | `fix/p0-preview-signing-type` accepts the pipeline's `test-signed` label alongside `test` and `persistent`, with regression tests for both pipeline labels. |
| P0 docs | Complete | SPEC copied; status, preview verification, network audit, IME API research, and tab/home audits recorded. |
| P0 baseline preview | Delivered and independently verified | [`preview-0.9.0.1-51422491269`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.1-51422491269) from `28be493f`; signed ARM32 AppX, CER, VCLibs, checksums, metadata, and provenance assets verified. Latest stable remains `v0.8.0.6`. |
| P1-P6 | P1/P2/P3/P5 delivered; P4 cloud blocked; P6 handoff ready | Incremental branches are integrated on dev; final ARM32 preview and CI passed. MobileCore cloud account/sync still lacks a verified API/scopes/callback/server contract. Device validation remains maintainer-only. |
| P2.0 network audit | Complete; implementation pending P0 | ARM runtime DLLs come from the hash-pinned 0.8.0.6 AppX while headers come from x64 vcpkg; actual ARM curl/OpenSSL features are unknown. Confirmed port defects: cross-origin redirects can reapply original URL credentials, diagnostics retain full URLs/queries, private session isolation is absent, and suspend flush can time out. Reference AppX lacks `nghttp2.dll`; HTTP/2 must not be claimed. |
| P2.0 security fix | Implemented on isolated branch | `fix/p2-network-security` guards redirect credentials and redacts URL logs; host tests pass. ARM32 preview/device validation waits for P0 baseline and integration. |
| P2.4 IME audit | Complete; implementation pending P0 | Current input/textarea path batches to one suffix replacement, but still rewrites the full value, ignores selection, and contenteditable loops DeleteBackward. No device evidence yet proves the symptom is gone. |
| P2.4 WebKit API research | Complete | Fixed-commit source review confirms `setRangeText`/value setters do not provide editing events or undo. The robust path is focus/select range followed by WebCore `TypingCommand`/`insertText`; Apotheosis must implement the equivalent at its driver boundary and smoke-test beforeinput/contenteditable mapping. |
| P1.1 home audit | Complete; implementation pending P0 | Offline renderer exists, but search entry, shortcut management, theme adaptation, privacy-aware empty states, and distinct new-tab/home/startup behavior are missing. |
| P1.2 error audit | Complete; implementation pending P0 | Confirmed raw HTML injection, scheme-only lock, swallowed live-navigation failures, false cancellation timeouts, stale static HTML, missing structured categories/actions, and unredacted URL logs. |
| P1.4 tabs audit | Complete; implementation pending P0 | Current tabs are single-hot-Page metadata plus three snapshots; switching always reloads. Stable IDs, transition cleanup, stale-event guards, close/reopen/cap, and regular-tab persistence are safe first stages. No-reload sessions and private isolation remain architectural work. |
| Isolated PR #9 | Delivered and independently verified | `fix/p2-network-security` blocks cross-origin redirect credential reuse and redacts URL logs; merged as `b304730`. [`preview-0.9.0.2-51436231682`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.2-51436231682) passed ARM32 build/sign/publish in 49m50s and independent verification. Device redirect/TLS tests remain. |
| Isolated PR #10 | Delivered and independently verified | `fix/p1-error-page-safety` hardens trusted error HTML with escaping, bounds, CSP, viewport, and themes; merged as `7c5efc7`. [`preview-0.9.0.3-51446033570`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.3-51446033570) passed ARM32 build/sign/publish in 6m43s and independent verification. |
| Isolated PR #11 | Merged into dev branch | `test/p2-ime-fixture` (`96ee54c`) added the offline privacy-safe IME fixture and CI constraint check; CI run 51399103247 passed and the branch fast-forwarded dev to `575e606`. |
| P2.0 runtime provenance | Delivered and independently verified | PR #13 plus path/packaging fixes (`de135e5`) records source AppX and 24 network DLL hashes/imports/`nghttp2` presence. [`preview-0.9.0.1-51434382798`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.1-51434382798) passed ARM32 build/sign/publish in 7m01s with the exact-key cache; independent verifier passed and `nghttp2_present` is false. |
| P2.4 range ABI | Delivered and independently verified | `fix/p2-ime-range-editing` adds synchronized selection/range editing APIs for input/textarea; merged as `3c50be8`. [`preview-0.9.0.4-51447764811`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.4-51447764811) passed ARM32 build/sign/publish in 7m12s and independent verification. Harness routing, contenteditable mapping, and device smoke tests remain. |
| P1.4 stable tab IDs | Delivered and independently verified | `fix/p1-tab-stable-ids` keys async snapshots and switcher callbacks by immutable tab id; merged as `99e8a78`. [`preview-0.9.0.5-51449563255`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.5-51449563255) passed ARM32 build/sign/publish in 6m15s and independent verification. Transition cleanup, persistence/caps, and no-reload sessions remain. |
| P1.4 transition cleanup | Delivered and independently verified | `fix/p1-tab-transition-cleanup` centralizes gesture/overlay/keyboard cleanup, snapshot capture, operation invalidation, watchdog/loading reset, and pending-navigation cancellation; merged as `8e038fe`. [`preview-0.9.0.6-51451148382`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.6-51451148382) passed ARM32 build/sign/publish in 7m12s and independent verification. |
| P1.4 tab persistence | Delivered and independently verified | `fix/p1-tab-persistence` adds schema-versioned, bounded, atomically replaced `tabs.json` metadata persistence; merged as `bc0f2c2` plus MSVC fix `cb71b9c`. [`preview-0.9.0.7-51453988945`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.7-51453988945) passed ARM32 build/sign/publish in 6m45s and independent verification. Device suspend/relaunch and corrupt-file tests remain. |
| P1.1 home search entry | Delivered and independently verified | `fix/p1-home-search-entry` adds an offline `about:search` action focusing the native address bar and dark color-scheme CSS; merged as `16e18a8`. [`preview-0.9.0.8-51455511831`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.8-51455511831) passed ARM32 build/sign/publish in 6m58s and independent verification. |
| P1.3 address normalization | Delivered and independently verified | `fix/p1-shell-address-normalization` adds a pure address model for localhost/IPv6/about URLs, URL spaces, and UTF-8 percent-encoded search queries; merged as `0f566e5` plus C++14 fix `b578213`. [`preview-0.9.0.9-51458356050`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.9-51458356050) passed ARM32 build/sign/publish in 7m09s and independent verification. |
| P1.3 security indicator | Delivered and independently verified | `fix/p1-shell-security-indicator` distinguishes pending/secure/insecure/failed navigation and prevents a green lock after failed HTTPS; merged as `02332dd`. [`preview-0.9.0.11-51460036411`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.11-51460036411) passed ARM32 build/sign/publish in 6m59s and independent verification. |
| P1.3 address context actions | Delivered and independently verified | `fix/p1-shell-context-actions` adds long-press/right-click Paste and go and Copy URL actions with clipboard trimming and Back dismissal; merged as `2e288f3`. [`preview-0.9.0.13-51461482082`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.13-51461482082) passed ARM32 build/sign/publish in 7m23s and independent verification. Device gesture/clipboard checks remain. |
| P2.3 AudioGraph startup | Delivered and independently verified | `fix/p2-media-audio-startup` rejects unconnected graph startup and leaves connection failure retryable; merged as `362aa89`. [`preview-0.9.0.14-51463059748`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.14-51463059748) passed ARM32 build/sign/publish in 5m25s and independent verification. Device audio output checks remain. |
| P2.3 AudioGraph generation | Delivered and independently verified | `fix/p2-media-audio-generation` invalidates stale endpoint/graph/output-node continuations and quantum callbacks; merged as `6700015`. [`preview-0.9.0.15-51464245630`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.15-51464245630) passed ARM32 build/sign/publish in 6m03s and independent verification. Device async race checks remain. |
| P3 UIBridge callback lock | Delivered and independently verified | `fix/p3-uibridge-callback-lock` runs select/file WebCore callbacks after releasing the non-recursive queue mutex while preserving generation/order; merged as `83fb3a2`. [`preview-0.9.0.16-51465616053`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.16-51465616053) passed ARM32 build/sign/publish in 5m19s and independent verification. Device DOM dispatch checks remain. |
| P3 GPU present fallback | Delivered and independently verified | `fix/p3-gpu-present-fallback` checks make-current/GL/swap results, latches software fallback, fills RGBA in the same call, and makes the host follow the actual paint path; merged as `6d1c10d` plus compile fix `4a1e776`. [`preview-0.9.0.17-51468760438`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.17-51468760438) passed ARM32 build/sign/publish in 7m12s and independent verification. Device failure injection remains. |
| P3 perf nav snapshot | Delivered and independently verified | `fix/p3-perf-nav-snapshot` preserves the last completed navigation independently of CSV ring flushes and flushes buffered rows before disable/path changes; merged as `b122af8`. [`preview-0.9.0.18-51470235321`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.18-51470235321) passed ARM32 build/sign/publish in 54m27s and independent verification. |
| P3 frame budget metrics | Delivered and independently verified | `fix/p3-perf-frame-budget` adds bounded p50/p95, late/drop, engine CPU, and GPU/software metrics with schema-2 columns appended after the original 67; merged as `6165127`. [`preview-0.9.0.20-51484275132`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.20-51484275132) passed ARM32 build/sign/publish in 54m26s and independent verification. |
| P3 apple.com JIT crash triage | Diagnostics delivered; root cause awaiting device evidence | `c3f6908` adds PC-code capture and effective DFG/RegExp/forceICFailure logging; [`JIT-APPLE-CRASH-TRIAGE.md`](JIT-APPLE-CRASH-TRIAGE.md) records the collection/interpretation procedure and the corrected register audit. `794f50c` adds a device DataIC stress page and retracts an unsubstantiated GetByVal change. CI 51551784682 passed and [`preview-0.9.0.27-51551777750`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.27-51551777750) passed ARM32 build/sign/publish in 7m9s plus independent verification. No crash fix is claimed yet. |
| P4 local bookmark store | Delivered and independently verified | `fix/p4-bookmark-store` adds stable IDs/revisions/tombstones, bounded v2 JSON, one-time legacy TSV migration, atomic replacement, and UI routing; merged as `0a9c4df` plus MSVC IO fixes `159b893`/`054f4ad`. [`preview-0.9.0.19-51481529997`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.19-51481529997) passed ARM32 build/sign/publish in 6m19s and independent verification. No cloud-sync claim. |
| P4 MobileCore contract | Public contract audited; live sync blocked | [`P4-MOBILECORE-CONTRACT.md`](P4-MOBILECORE-CONTRACT.md) records the public OpenAPI PKCE/sync request contract and shipped-client evidence. Apotheosis still needs its own OAuth client registration, approved redirect, sync response/conflict semantics, and bookmark namespace. Store client IDs must not be reused. |
| P5 stable update checker | Delivered and independently verified | `fix/p5-update-checker` uses the canonical `MoonlightLabCN/Project-Apotheosis` latest-release feed, strict stable `vX.Y.Z.W` parsing, prerelease/draft rejection, bounded JSON, and escaped-Unicode handling; merged as `985d509` plus compile fix `92ae4c7`. [`preview-0.9.0.22-51493669737`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.22-51493669737) passed ARM32 build/sign/publish in 7m12s and independent verification. |
| P5 UA mode toggle | Delivered and independently verified | `fix/p5-ua-toggle` centralizes mobile/desktop/custom UA precedence and makes the mode toggle clear custom override before reload; merged as `fa05a4e`. [`preview-0.9.0.23-51495767044`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.23-51495767044) passed ARM32 build/sign/publish in 7m15s and independent verification. Device UA observation remains. |
| P5 timestamped history | Delivered and independently verified | `fix/p5-history-records` adds timestamped stable-ID history, revisit deduplication, single-entry deletion, legacy TSV migration, and atomic bounded JSON; merged as `51e705b`. [`preview-0.9.0.24-51497243498`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.24-51497243498) passed ARM32 build/sign/publish in 5m07s and independent verification. Device suspend/relaunch checks remain. |
| P5 download retry/state | Delivered and independently verified | `fix/p5-download-retry` persists Active/Completed/Failed records, recovers interrupted transfers, adds stable-ID Retry with fresh filenames, and preserves failed `.part` files; merged as `fbb1b62` plus compile fix `b0754fa`. [`preview-0.9.0.25-51500719395`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.25-51500719395) passed ARM32 build/sign/publish in 5m05s and independent verification. Progress/cancel/Range resume remain. |
| P5 upload selection/cleanup | Delivered and independently verified | `fix/p5-upload-cleanup` makes multi-file copy all-or-error, bounds staging, retains paths through engine consumption, and sweeps orphans; merged as `eea184a` plus C++/CX compile fix `157b09d`. [`preview-0.9.0.26-51502889154`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.26-51502889154) passed ARM32 build/sign/publish in 5m20s and independent verification. Device picker/upload checks remain. |
| P6 integrated final preview | Delivered and independently verified | Handoff PR #23 targets `media-mf` without auto-merge. Exact HEAD `447ec54` passed CI 51505308910/51505335935 and [`preview-0.9.0.26-51505345841`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.26-51505345841) passed ARM32 build/sign/publish in 7m15s plus independent verification. |
| P0 release retry hardening | Implemented on isolated branch | `ci/p0-release-retry` verifies artifact checksums before publish, rejects private signing files, recovers an existing tag with a missing release, rechecks tag SHA, and verifies required release assets. |
| P0 persistent signing fix | Implemented on release retry branch | Persistent PFX loading now requires a private key and exports the public CER before trust/verification; the ephemeral certificate path also uses the correct `X509Certificates.X509KeyUsageFlags` type observed failing in run 51395509563. |
| P0 package asset fix | Implemented on release retry branch | Removed the incorrect requirement to package `WebCoreDriver-gpu.dll`; the driver is statically linked into `Harness.exe`, and the full-host size/ARM PE checks remain. Signing/package verification lives in `apotheosis-sign-package.ps1` so the cache-keyed `apotheosis-build.ps1` stays byte-identical and the completed WebKit cache can be reused. |
| P0 cache readiness fix | Implemented on isolated branch | Cache probe `51414115970` confirmed an exact-key WebKit cache contains all required libraries and `compile_commands.json` but lacks the redundant stamp. `ci/p0-cache-readiness` validates exact-key caches by artifacts when the stamp is absent and logs missing artifacts explicitly. |
| P0 publish tag fix | Implemented on isolated branch | `ci/p0-publish-tag-check` resolves both direct and peeled tag refs so lightweight tags created by `gh release create --target` and existing annotated tags are compared by commit SHA. |

## Existing release/version inventory

- Latest stable tag observed: `v0.8.0.6`.
- Existing prerelease backups: `backup-0.8.0.9-20261101`, `ux-backup-0.9.0.0-20261101`.
- Backup manifests read from the actual AppX payloads: `0.8.0.9` and `0.9.0.0`; both preserve `EdgeHTMLReborn.Harness`, Publisher `CN=EdgeHTMLReborn`, ARM, and minimum OS `14393`.
- Selected next preview version: `0.9.0.1`.

## Blockers and maintainer-only items

- Persistent trusted signing PFX/password are not present in the repository. Until securely configured, previews must be clearly marked test-signed and cannot be claimed as verified in-place upgrades.
- Real-device behavior, GPU/JIT execution, website compatibility, OAuth account interaction, and upgrade installation require maintainer/device validation.
- The apple.com JIT crash remains blocked on device evidence: exact URL, JIT mode 1/2, and `LocalState\crash.txt`, `stage.txt`, `jitdiag.txt`, `settings.ini`, `browse-log.txt`. The latest diagnostic preview is [`preview-0.9.0.27-51551777750`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.27-51551777750); no root cause or crash fix is claimed.
- MobileCore cloud sync remains blocked pending an Apotheosis OAuth client registration and the missing sync response/conflict contract documented in [`P4-MOBILECORE-CONTRACT.md`](P4-MOBILECORE-CONTRACT.md).

## Local validation before P0 CI run

- `actionlint` passed for all workflows.
- All 162 tracked PowerShell files parsed successfully with PowerShell 7.4.6.
- Both Python CI scripts passed `py_compile`.
- Workflow YAML parsed successfully.
- `git diff --check` passed.
- These checks do not replace the Windows ARM32 build or Lumia runtime tests.
- Lightweight CI passed for P0 commit `6f65284769e26669c8697e1dc362caeb2b137398`: [run 51395509613](https://github.com/MoonlightLabCN/Project-Apotheosis/actions/runs/51395509613).
- Lightweight CI passed after merging PR #12: [run 51411865416](https://github.com/MoonlightLabCN/Project-Apotheosis/actions/runs/51411865416).
- Lightweight CI passed for the final P0 baseline fixes: [run 51416986281](https://github.com/MoonlightLabCN/Project-Apotheosis/actions/runs/51416986281).
- Full ARM32 CI completed WebKit/cache, driver, and AppX stages but failed in Sign for commit `6f652847`: [run 51395509563](https://github.com/MoonlightLabCN/Project-Apotheosis/actions/runs/51395509563). The failure was the wrong `X509KeyUsageFlags` namespace; PR #12 fixes it in the cache-preserving signing script.
- Downloaded previews can be independently checked with [`tools/verify-preview.py`](../tools/verify-preview.py); see [`PREVIEW-VERIFICATION.md`](PREVIEW-VERIFICATION.md).
- P0 final run [`51422491269`](https://github.com/MoonlightLabCN/Project-Apotheosis/actions/runs/51422491269) restored the complete WebKit cache, skipped Engine compilation, rebuilt the driver/AppX, signed and verified the package, uploaded assets, and published the prerelease successfully.
- The downloaded final preview passed `tools/verify-preview.py` for version `0.9.0.1`, commit `28be493f2f43a06b337bd64d870fa19ac7514df7`, publisher `CN=EdgeHTMLReborn`; the tag resolves to that commit and latest stable remains `v0.8.0.6`.
- Follow-up lightweight CI hardening: probe workflow now ignores documentation-only pushes, and AppX version checks require a strictly increasing four-part numeric version. Comparison cases were tested locally.

## Delivery log

| Node | Commit | Actions run | Preview | AppX version / signing | Automated checks | Device tests / blockers |
|---|---|---|---|---|---|---|
| P0 baseline | `28be493f` | [`51422491269`](https://github.com/MoonlightLabCN/Project-Apotheosis/actions/runs/51422491269) | [`preview-0.9.0.1-51422491269`](https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/preview-0.9.0.1-51422491269) | `0.9.0.1` / test-signed | ARM32 build, signature/package/assets, checksums, cache reuse, publish, and independent verifier passed | Device install, upgrade, runtime, GPU/JIT, network, media, IME, and background tests pending |

## Post-baseline integration order

After the exact P0 baseline succeeds and its `0.9.0.1` preview is verified, integrate in this order:

1. PR #13 — ARM network runtime provenance (`0.9.0.1`, no bump).
2. PR #9 — network credential/log hardening (`0.9.0.2`).
3. PR #10 — trusted error-page hardening (`0.9.0.3`).
4. PR #14 — IME selection/range ABI (`0.9.0.4`).
5. PR #15 — stable tab identities (`0.9.0.5`).
6. PR #16 — centralized tab transition cleanup (`0.9.0.6`).
7. PR #18 — bounded regular-tab metadata persistence (`0.9.0.7`).
8. PR #19 — home search entry and dark theme (`0.9.0.8`).

PRs #12 and #13 may swap. PRs #9 → #10 → #14 → #15 → #16 are a hard ancestry chain. A disposable-clone simulation of the full sequence passed all host/structural checks and preserved byte-identical ABI headers. Known textual conflicts are limited to `.github/workflows/ci.yml`, `docs/DEVELOPMENT-STATUS.md`, and `docs/P2-NETWORK-AUDIT.md`; preserve the current dev ledger/jobs and union the network audit sections.

Do not change the full-workflow cache-key expressions before the cache-backed P0 rerun. The current baseline run will save its completed WebKit cache under the existing key; changing the expression first would force another clean compile.
