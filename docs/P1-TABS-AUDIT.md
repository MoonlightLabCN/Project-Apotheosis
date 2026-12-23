# P1.4 Multi-Tab Audit

Date: 2026-12-24  
Scope: static audit of `dev/apotheosis-mobilecore-preview`; no device/runtime verification.

## Verdict

The current implementation is a single-hot-Page tab manager with serializable metadata and a three-frame placeholder cache. Switching always tears down the old Page and reloads the target URL. It is not multi-session browsing.

## Capability matrix

| Area | Status | Evidence |
|---|---|---|
| Per-tab URL/title/nav history | Implemented logically | `MainPage.xaml.h:47-52`, `MainPage.xaml.cpp:8432-8480` |
| Forward/back | URL stack; reloads | `MainPage.xaml.cpp:5578-5589`, `2517-2522` |
| Favicon | Missing | `MainPage.xaml.h:47-65` |
| Loading/error/queued state | Missing as persisted tab fields | `MainPage.xaml.h:577`, `MainPage.xaml.cpp:8468-8480` |
| Scroll/zoom retention | Partial; settled state and exact URL/viewport only | `MainPage.xaml.cpp:8443-8451`, `2614-2627` |
| Switch behavior | Reload | `MainPage.xaml.cpp:8479-8480`, `WebCoreDriver.cpp:5286` |
| Snapshot previews | Placeholder only; max three | `MainPage.xaml.cpp:8317-8429` |
| New/switch/close | Implemented | `MainPage.xaml.cpp:8483-8533` |
| Long-press new tab | Queued record, not background load | `MainPage.xaml.cpp:6758-6785`, `6798-6803` |
| `window.open` | Limited URL handoff; no opener/postMessage | `MainPage.xaml.cpp:7935-7967`, `PortChromeClient.cpp:166-179` |
| Close others/all | Missing | `MainPage.xaml.cpp:8556-8607` |
| Reopen closed | Missing | `MainPage.xaml.cpp:8504-8524` |
| Tab cap | Missing; only snapshots capped | `MainPage.xaml.cpp:8317` |
| Ordinary tab persistence | Missing | `MainPage.xaml.cpp:1359-1366`, `7434-7499` |
| Private mode | Missing and unsafe to claim | `PortNetworkStorageSession.cpp:53-70` |
| Background resource suppression | Not equivalent to suspended JS | `MainPage.xaml.cpp:5397-5404` |

## Concrete defects

1. UI-request routing is only partially generation-scoped; `window.open` kind 8 can create a tab after a switch.
2. Tab transitions do not dismiss all old page-scoped overlays.
3. Snapshot identity uses index + URL, so same-URL tabs can receive the wrong snapshot after index shifts.
4. `OpenUrlInNewTab` bypasses common transition cleanup and writes loading state directly.
5. No ordinary recovery contract exists; startup always creates one home tab.
6. No private-mode security guarantee is supportable with the process-default storage session.
7. `StopLiveMode` stops shell presentation/audio but does not suspend Page timers/network/JS.

## Staged plan

### Stage A — single-session correctness

- Add immutable `tabId`, schema version, state enum, last-access sequence, and optional favicon.
- Centralize new/switch/close/window.open/long-press transitions through one cleanup helper.
- Scope UI requests with tab ID + operation/session generation; dismiss stale overlays immediately.
- Key snapshots by tab ID + capture generation + URL.
- Add explicit queued/reloaded/form-state-not-restored UX.

### Stage B — usability and persistence

- Add close-others/close-all with confirmation, bounded reopen stack, and a regular-tab cap.
- Persist regular tabs only in a versioned, size-bounded, atomically replaced JSON file.
- Restore one active tab and leave others queued; exclude forms, JS heap, passwords, and private data.
- Improve switcher cards with low-cost previews and explicit state.
- Add fixtures for 1/5/10/20 tabs, rapid switching, close-left/active/last, cancellation, same-URL snapshot races, stale events, corrupt session files, and suspend/relaunch.

### Stage C — bounded session retention

Actual no-reload switching requires multiple Page/FrameView lifetimes and per-session UI/network/rendering state. Start with a two-session feasibility spike behind a feature flag and a fixed memory budget; do not jump to 20 live Pages.

### Stage D — private mode

Requires a distinct NetworkStorageSession/cookie jar, cache/storage partition, history suppression, teardown semantics, and device tests. Until then, do not expose or claim private browsing.

## Acceptance boundary

Stages A+B can truthfully deliver practical managed tabs with recovery while documenting single-session reload limitations. They do not satisfy no-reload multi-session retention, real background work, or private isolation.

## Stable identity branch

`fix/p1-tab-stable-ids` assigns every tab an immutable id and uses that id for asynchronous snapshot delivery and tab-switcher callbacks. This prevents a late snapshot or click from affecting a different tab after a close/reorder shifts vector indices. It does not change the single-hot-Page reload model; transition cleanup, persistence, caps, and no-reload sessions remain follow-up work.

`fix/p1-tab-transition-cleanup` centralizes gesture termination, overlay/keyboard dismissal, optional snapshot capture, operation invalidation, watchdog reset, loading reset, and pending-first-navigation cancellation. New-tab, window.open, restore/switch, and last-tab close paths use the same helper.

`fix/p1-tab-persistence` adds schema-versioned, size-bounded `tabs.json` metadata persistence with same-directory temp-file replacement. It restores ordinary tab URL/title/navigation/viewport metadata, keeps non-active tabs queued, and never persists form values, JS heaps, passwords, snapshots, or private-session data. Startup performs one navigation for the active tab. Device suspend/relaunch and corrupt-file behavior remain to be tested.
