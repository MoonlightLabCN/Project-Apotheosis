#!/usr/bin/env python3
"""Structural guards for the WinRT-independent bookmark store integration."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[2]
main = (root / "harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
header = (root / "harness/MainPage.xaml.h").read_text(encoding="utf-8")
project = (root / "harness/Harness.vcxproj").read_text(encoding="utf-8")
store = (root / "harness/BookmarkStore.cpp").read_text(encoding="utf-8")
manifest = (root / "harness/Package.appxmanifest").read_text(encoding="utf-8")
workflow = (root / ".github/workflows/ci.yml").read_text(encoding="utf-8")
version_match = re.search(r'<Identity[^>]*Version="(\d+)\.(\d+)\.(\d+)\.(\d+)"', manifest)
manifest_version = tuple(map(int, version_match.groups())) if version_match else ()

checks = {
    "project compiles BookmarkStore.cpp": '<ClCompile Include="BookmarkStore.cpp">' in project,
    "page owns a BookmarkStore": "BookmarkStore m_bookmarkStore" in header,
    "load uses v2 plus one-time legacy migration": 'WideToUtf8(d + L"\\\\bookmarks.json")' in main
        and 'WideToUtf8(d + L"\\\\bookmarks.tsv")' in main,
    "toggle routes through domain store": "m_bookmarkStore.remove(WideToUtf8(m_currentUrl), now)" in main
        and "m_bookmarkStore.upsert(WideToUtf8(m_currentUrl)" in main,
    "drawer delete routes through domain store": "s->m_bookmarkStore.remove(WideToUtf8(u), now)" in main,
    "clear routes through tombstones": "m_bookmarkStore.clear(" in main,
    "legacy TSV is read-only in production": not re.search(
        r"WriteEntries\([^\n]*bookmarks\.tsv|ofstream[^\n]*bookmarks\.tsv", main),
    "store is network-free": not re.search(r"curl|WinRT|Windows::Web|HttpClient|https://api\.", store),
    "atomic save uses temporary replacement": 'm_finalPath + ".tmp"' in store and "replaceFile(tempPath, m_finalPath)" in store,
    "manifest version includes bookmark-store delivery": len(manifest_version) == 4
        and manifest_version >= (0, 9, 0, 19),
    "CI compiles and runs host tests": "tests/shell/test_bookmark_store.cpp" in workflow
        and "check_bookmark_wiring.py" in workflow,
}

failed = [name for name, ok in checks.items() if not ok]
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
if failed:
    sys.exit(1)
print("bookmark store wiring checks passed")
