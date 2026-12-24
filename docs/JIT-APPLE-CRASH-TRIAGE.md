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
- A source audit rechecked the neighboring `GetByVal` / `InByVal` register
  sets. Their `ArrayProfile*` is the fourth typed argument and lands in r5
  after two 64-bit `EncodedJSValue` arguments; they do not alias r9. Only
  `PutByVal`, with three 64-bit values before the profile pointer, has the
  confirmed r9 alias. No additional current-default defect was proven.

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
