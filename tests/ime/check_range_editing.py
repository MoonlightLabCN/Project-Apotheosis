from pathlib import Path
import re


port = Path("port/WebCoreDriver.h").read_text(encoding="utf-8")
harness = Path("harness/WebCoreDriver.h").read_text(encoding="utf-8")
driver = Path("port/WebCoreDriver.cpp").read_text(encoding="utf-8")
manifest = Path("harness/Package.appxmanifest").read_text(encoding="utf-8")

for needle in (
    "typedef struct WebCoreImeEditingState",
    "int WebCoreGetImeEditingState(WebCoreImeEditingState* out);",
    "int WebCoreReplaceImeRange(unsigned start, unsigned deleteLength, const char* utf8, uint8_t* outRGBA);",
):
    if needle not in port or needle not in harness:
        raise SystemExit(f"IME range ABI mismatch: {needle}")

for needle in (
    "int WebCoreGetImeEditingState(WebCoreImeEditingState* out)",
    "int WebCoreReplaceImeRange(unsigned start, unsigned deleteLength, const char* utf8, uint8_t* outRGBA)",
    "input.setSelectionRange(start, start + deleteLength);",
    "textarea.setSelectionRange(start, start + deleteLength);",
    'lf->editor().command("insertText"_s).execute(text)',
    "int WebCoreReplaceImeSuffix(const char* oldUtf8, const char* newUtf8, uint8_t* outRGBA)",
):
    if needle not in driver:
        raise SystemExit(f"IME range implementation missing: {needle}")

version = tuple(map(int, re.search(r'Version="(\d+)\.(\d+)\.(\d+)\.(\d+)"', manifest).groups()))
if version < (0, 9, 0, 4):
    raise SystemExit("IME range ABI change requires AppX version 0.9.0.4")

print("IME range editing ABI checks passed")
