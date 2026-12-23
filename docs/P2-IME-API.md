# P2.4 WebKit Editing API Notes

Verified against WebKit commit `5220e80b97a253c60ed899361654142ab5021998` on 2026-12-24.

## Verdict

No single DOM API in this revision replaces an arbitrary UTF-16 range across input, textarea, and contenteditable while providing selection handling, beforeinput/input, and undo.

The smallest robust WebKitGTK-native sequence is:

1. Focus the target and select the exact range with JavaScript.
2. Wait for that JavaScript evaluation to finish.
3. Call `webkit_web_view_execute_editing_command_with_argument(view, "insertText", replacement_utf8)`.

This routes through WebCore `TypingCommand`, creates an undo step, and dispatches editing input events. The resulting caret is immediately after the inserted text.

## Why not setRangeText or value setters

- `HTMLTextFormControlElement::setRangeText()` uses UTF-16 offsets and updates selection, but calls `setValue(..., DispatchNoEvent, DoNotSet)`. It creates no undo step and dispatches no beforeinput/input.
- `.value` setters also default to no editing events and create no undo.
- `setRangeText` is appropriate only when events and undo are not required.

## Selection sequence

- input/textarea: `el.focus(); el.setSelectionRange(start, end, direction);`
- contenteditable: focus, build a DOM `Range` from UTF-16 code-unit offsets, then replace the current selection. Use `setBaseAndExtent` when backward selection direction matters.
- After `insertText`, set a different post-selection explicitly if required.

An empty UTF-8 `insertText` argument deletes a non-empty selection and produces an `insertText` input event.

## Important quirks

- Do not substitute DOM `document.execCommand("insertText")` when beforeinput is mandatory for input/textarea; WebKit's imported WPT expects no beforeinput for that path.
- `InputEvent.getTargetRanges()` is empty by design for input/textarea.
- `TypingCommand::inputEventData()` is empty for contenteditable but populated for input/textarea.
- GTK API arguments are NUL-terminated UTF-8, so embedded U+0000 cannot be passed through this C API.
- Mapping global UTF-16 offsets to a contenteditable DOM Range is straightforward only for a single concatenated text-node model. `<br>`, block boundaries, and rendered newlines require explicit mapping.
- Internal `ReplaceRangeWithTextCommand::create(range, text)->apply()` is the exact WebCore primitive, but it is not a public WebKitGTK embedding API and returns without applying for a zero-character range.

## Project-specific consequence

Apotheosis does not use WebKitGTK's embedding API. The equivalent must be implemented at the existing WebCore driver boundary, preferably through the fixed baseline's Editor/TypingCommand path. A target-build smoke test must verify beforeinput observability and contenteditable offset mapping before claiming the fix is complete.

## Primary evidence

- https://github.com/WebKit/WebKit/blob/5220e80b97a253c60ed899361654142ab5021998/Source/WebCore/html/HTMLTextFormControlElement.cpp#L298-L440
- https://github.com/WebKit/WebKit/blob/5220e80b97a253c60ed899361654142ab5021998/Source/WebCore/editing/EditorCommand.cpp#L548-L551
- https://github.com/WebKit/WebKit/blob/5220e80b97a253c60ed899361654142ab5021998/Source/WebCore/editing/Editor.cpp#L1208-L1284
- https://github.com/WebKit/WebKit/blob/5220e80b97a253c60ed899361654142ab5021998/Source/WebCore/editing/TypingCommand.cpp#L413-L430
- https://github.com/WebKit/WebKit/blob/5220e80b97a253c60ed899361654142ab5021998/Source/WebCore/editing/ReplaceRangeWithTextCommand.cpp#L57-L92
