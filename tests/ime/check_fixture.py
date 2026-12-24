from pathlib import Path


text = Path("tests/ime/index.html").read_text(encoding="utf-8")
required = (
    "default-src 'none'",
    'data-length="10"',
    'data-length="100"',
    'data-length="1000"',
    'data-length="10000"',
    "compositionstart",
    "compositionupdate",
    "compositionend",
    "MutationObserver",
    "never input text",
)
for needle in required:
    if needle not in text:
        raise SystemExit(f"IME fixture missing: {needle}")

for forbidden in ("fetch(", "XMLHttpRequest", "WebSocket("):
    if forbidden in text:
        raise SystemExit(f"IME fixture violates privacy/offline rule: {forbidden}")

print("IME fixture privacy/offline checks passed")
