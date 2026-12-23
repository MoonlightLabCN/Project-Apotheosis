# IME regression fixture

`index.html` is an offline, deterministic fixture for incremental editing tests on Lumia. It uses synthetic text only and makes no network requests.

## Fields

- Plain input, password input, and search input.
- Multiline textarea.
- Contenteditable region.
- Fill buttons for 10, 100, 1000, and 10000 characters.

## Recorded data

The fixture records event type, target kind, current length, selection offsets, input type, composition data length, mutation counts, and timestamps. It never records input values, candidate words, passwords, URLs, or chat content.

## Manual matrix

1. Open the fixture from a local server or packaged test page.
2. Fill each synthetic length and reset results.
3. Exercise ASCII append, candidate commit, multi-character commit, middle insertion, selected-range replacement, backspace, emoji, combining characters, Japanese, Enter, and multiline input.
4. Repeat for input, textarea, contenteditable, password, and search.
5. Export/copy only the JSON result summary for analysis.

## Acceptance measurements

For each effective edit, record C ABI call count, beforeinput/input counts, mutation callbacks, layout/paint/present counts, final selection, and p50/p95 latency over at least 30 repetitions on the same device/build. Do not infer device latency from the host fixture.
