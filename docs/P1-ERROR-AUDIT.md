# P1.2 Error Page and Loading Feedback Audit

Date: 2026-12-24  
Scope: static source audit; no build or device test.

## Confirmed defects

1. **Trusted-page HTML injection:** `MakeErrorHtml` concatenates raw URL and error text into HTML without `HtmlEscape`, length limits, CSP, or a trusted-page origin. Scripts are disabled by the static renderer, but arbitrary trusted-looking markup and links are accepted.
2. **Misleading security state:** the lock icon is scheme-only, so DNS and certificate failures under an `https://` URL can still show a green lock. Certificate validation itself remains fail-closed and must not be bypassed.
3. **Live-session failures are swallowed:** click/Enter/live-tick navigation failures can leave the previous document and title looking current.
4. **Cancellation can become a false timeout:** `LoadingFrameLoaderClient` ignores all cancellations instead of only those that will continue with another load.
5. **Stale static HTML:** Stop/watchdog do not clear or generation-tag `m_staticHtml`; rotation can replay old home/error HTML under a newer URL.
6. **No structured error category:** transport, TLS, HTTP, cancellation, engine, and subresource failures collapse into one global string; HTTP status is not retained.
7. **Error UI is not actionable or theme-safe:** no retry/back/network/settings actions, no collapsed redacted diagnostics, no dark theme, and no viewport metadata.

## Positive behavior to preserve

- Top-level stale-callback protection uses cancellation flags and `m_opSeq`.
- Server HTTP error bodies remain normal WebCore documents; do not replace all >=400 responses with a local error page.
- Certificate errors are not retried or bypassed.
- Existing toolbar Reload works.

## Minimal implementation plan

1. Add an append-only structured navigation-result C ABI and keep both headers identical: generation, main-frame category, curl code, ResourceError type, HTTP status, committed flag, sanitized URL, and retryability.
2. Populate results only from main-frame callbacks; retain response status without changing the existing `PolicyAction::Use` behavior.
3. Ignore cancellation only when `WillContinueLoading::Yes`; otherwise return a distinct terminal cancellation.
4. Harden `MakeErrorHtml` immediately: escape dynamic fields, cap lengths, add viewport/theme metadata and restrictive CSP, and use a trusted static-render path with no remote resources.
5. Introduce one shell navigation-state object containing page kind, generation, static HTML, and security state; clear or invalidate it on navigation, Stop, watchdog, and tab switch.
6. Route click, Enter, and live-tick main-frame failures through one error presenter; cancellation keeps/restores the old page.
7. Replace the scheme-only lock with loading/unverified, secure, insecure, and certificate-error states.
8. Add native Retry, Back, network settings, app settings, and collapsed redacted diagnostics.
9. Redact userinfo/query/fragment from URL logs.

## Regression matrix

- Malicious quote/HTML URL.
- DNS, connect, and timeout failures.
- Expired/self-signed certificate: remains failure, no green lock, no bypass.
- Unsupported scheme.
- HTTP 404/500 with distinctive server body: body remains visible.
- Stop during load.
- Rapid A to B navigation with late A failure.
- JS/form navigation failure.
- Rotation after Stop/watchdog.
- Airplane-mode rendering.
- Light/dark themes and narrow/landscape layouts.

## Isolated hardening branch

`fix/p1-error-page-safety` implements the immediate trusted-page hardening: dynamic URL/error text is escaped and length-bounded, the page has a restrictive CSP and viewport/theme metadata, and no remote resources are referenced. Structured error categories, native actions, security-state UI, and stale-static generation handling remain follow-up work.
