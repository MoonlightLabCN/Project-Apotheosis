# P2.4 Incremental IME Audit

Date: 2026-12-24  
Scope: static audit of the current `dev/apotheosis-mobilecore-preview` branch. No build or device measurements were performed.

## Verdict

The old input/textarea path that cleared the field and replayed the whole buffer with multiple Backspace calls is no longer present. Commit `651e7e8` batches each native `TextChanged` into one suffix replacement C ABI call.

The reported symptom is not proven fixed: every input/textarea edit still reconstructs and sets the entire value, ignores the real DOM selection/caret, and can replace the whole value when the native IME rewrites its hidden buffer. Contenteditable still loops `DeleteBackward` once per grapheme.

## Current path

1. `OpenKeyboard` focuses the hidden `ImeBox` and clears only its native buffer.
2. `OnImeTextChanged` finds a common prefix and posts one `WebCoreReplaceImeSuffix(oldSuffix, newSuffix)` request.
3. The driver validates that `oldSuffix` is at the end of the current input/textarea value, calls `setValue` on the full new string, and dispatches one input event.
4. Backspace uses the same suffix path while the hidden buffer is nonempty, then calls an end-only key action when it becomes empty.
5. Contenteditable deletes the old suffix through repeated `DeleteBackward` commands and then inserts the replacement.

## Gaps

- No editing-state ABI returns selectionStart/selectionEnd, caret, target generation, or value version.
- Middle-of-text insertion and selected-range replacement target the value end.
- Common-suffix minimization is absent, so unchanged trailing text is deleted and reinserted.
- `m_lastImeText` advances before engine acknowledgement and is not reconciled on edit refusal or DOM mutation.
- Queued edits are not guarded by session/target generation and can affect a newly focused field or page.
- Direct `setValue` has no visible beforeinput dispatch or undo transaction.
- Contenteditable still has the repeated Backspace loop.
- `CloseKeyboard` clears `ImeBox` without the programmatic-write guard.
- Existing diagnostics record lengths and return codes but not edit type, range, latency, or event/paint counts.

## Safest incremental design

1. Add a versioned editing-state/result C ABI and keep both header copies identical.
2. Return target/session generation, value version, actual UTF-16 selection, and post-edit caret without logging text.
3. Keep the native hidden TextBox as the IME owner; do not replace the working composition stack.
4. Compute common prefix and suffix with surrogate-pair boundaries and send one atomic range edit.
5. Validate generation/value version immediately before mutation and reject stale requests.
6. Use the fixed WebKit baseline's editing transaction/API where possible; otherwise implement an explicit range replacement with selection update, one input event, and an undo regression.
7. Replace the contenteditable DeleteBackward loop with one selection replacement.
8. Advance hidden-buffer state only from engine acknowledgement; resync only at a safe composition boundary.
9. Leave InputPane geometry unchanged in the first fix.

## Privacy-safe fixture and measurements

Bundle offline HTML with input, textarea, contenteditable, password, and search variants using synthetic 10/100/1000/10000-character values. Observe beforeinput/input, composition events, selectionchange, key events, and MutationObserver. Log only event/inputType, lengths, ranges, operation IDs, timestamps, and counts.

Cases: ASCII append, synthetic pinyin candidate commit, multi-character commit, autocorrect/middle replacement, backspace, middle caret, selected range, emoji/surrogate pairs, combining characters, Japanese, Enter/multiline, focus/tab/overlay/rotation invalidation.

On the same Lumia 950 build/configuration, run at least 30 repetitions per case and report p50/p95 latency, C ABI calls, beforeinput/input events, mutation callbacks, layouts/paints, and UI presents. Do not invent measurements.

## Acceptance

- One effective native edit causes one range-edit C ABI call.
- No clear-then-refill and no repeated unchanged prefix/suffix mutation.
- One input event, plus one beforeinput when using the Editor path.
- Correct final selection/caret and preserved composition/undo.
- Edited-range cost does not grow with total text length.
- Real-device latency and redraw improvement are measured, not assumed.

## Range-editing ABI branch

`fix/p2-ime-range-editing` adds `WebCoreGetImeEditingState` and `WebCoreReplaceImeRange` for focused input/textarea fields. The replacement selects the exact UTF-16 range and executes WebCore's `insertText` editing command instead of assigning `.value`, so it can participate in beforeinput/input and undo. The legacy suffix API remains for compatibility. Harness routing, contenteditable mapping, target-build smoke tests, and device measurements remain follow-up work.
