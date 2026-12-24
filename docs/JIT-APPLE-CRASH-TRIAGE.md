# apple.com JIT crash triage

Status: awaiting device evidence for the new report. No root cause is claimed.

## What is known

- The settings page writes a cold-start `LocalState\jitdiag.txt` mode:
  - `0`: shipping policy, JIT off on this port.
  - `1`: JIT thunks with BaselineJIT tier-up off.
  - `2`: JIT with BaselineJIT tier-up on.
- The current port returns a real `PortSelectPopupMenu` from
  `PortChromeClient::createPopupMenu()`. The 2026-10-08
  `apple.com/iphone-18-pro` crash was a separate null-`RefPtr` crash in
  `HTMLSelectElement::showPopup`, not evidence for this new report.
- The ARM32 `PutByVal` r9/DataIC fix is present in
  `.github/scripts/apotheosis-webkit-jit.patch`.
- The pinned WebKit 2.54 source defaults `forceICFailure` to true on 32-bit
  after upstream disabled ARMv7 inline caching in WebKit bug 309496. The crash
  log now records the effective value so a device report can confirm it.
- Upstream WebKit bug 309496 / PR #60197 disabled ARMv7 JIT entirely after
  reporting breakage in polymorphic call linking and property inline caches.
  Apotheosis intentionally re-enables the 2.54 ARMv7 backend, so upstream no
  longer provides a supported regression baseline for this configuration.

## Evidence to collect

After reproducing the crash, collect these files from the app's `LocalState`:

```text
crash.txt
stage.txt
jitdiag.txt
settings.ini
browse-log.txt
```

Also record the exact URL, app version, device model, and whether the settings
page showed JIT mode `1` or `2`.

## How to read the next crash log

`stage.txt` must show the mode that was actually active, for example:

```text
jit-diag useJIT=1 canUseJIT=1 pool=[...] diagnosticMode=2 baseline=1 pid=...
```

`crash.txt` now records both the exception program counter and link register:

```text
context: pc=... lr=... sp=... r0=... r1=...
jit-context: mode=... useJIT=... baseline=... pool=[...)
jit-options: dfg=... regexp=... forceICFailure=...
memory pc-code address=...
memory lr-code address=...
```

Interpretation guide:

- `access=8` with a low fault address such as `0x100` or `0x40000` suggests a
  corrupted indirect call target, not a DEP failure.
- `pc` inside the JIT pool with `lr` also inside the pool points to generated
  code; use `pc-code` and `lr-code` bytes for disassembly.
- `pc` inside `Harness.exe` with a null register points to native WebCore/port
  code; symbolize the module offset against the exact preview EXE/PDB.
- `forceICFailure=0` on ARM32 is unexpected for the pinned 2.54 defaults and
  must be explained before attributing the crash to BaselineJIT.

## Current safe workaround

Keep JIT mode `0` or `1` until the device evidence identifies the failing path.
Do not reuse the MobileCore Store OAuth client or change unrelated JIT policy
while triaging this crash.

## Source-level defect found in the 2.54 BaselineJIT port

The ARM32 `GetByVal` register set has the same class of alias as the previously
fixed `PutByVal` case: `profileGPR` is r9, which is also `handlerGPR`. DataIC
dispatch loads an `InlineCacheHandler*` into r9 before the slow thunk passes it
as `ArrayProfile*`. An out-of-bounds or missing indexed read then calls
`ArrayProfile::setOutOfBounds()`, writing flag `1 << 1` at profile offset +8.
On ARM32 that offset is `InlineCacheHandler::m_next`, not `m_callTarget` at
+12. The corrupted `RefPtr` can fail later during handler-chain teardown or GC.

This path is reachable with `forceICFailure=true`: that option prevents new
inline caches from being installed, but the generic DataIC slow path still
receives the aliased profile pointer and updates its flags.

The 0.9.0.28 patch moves `GetByVal::profileGPR` to the metadata register r10 on
`WK_WINUWP && CPU(ARM_THUMB2)`, adds a no-overlap assertion including
`handlerGPR`, and rematerializes metadata on both the fast resume and after the
out-of-line slow thunk in `get_by_val` and `in_by_val`.
`tests/jit/check_arm32_dataic_registers.py` guards the patch shape in CI.

This is a proven source-level memory-corruption defect and a plausible crash
mechanism, but it is not yet confirmed as the apple.com root cause. Device
validation must compare the same URL under modes 1 and 2 and retain the new
PC/LR bytes if a crash remains.
