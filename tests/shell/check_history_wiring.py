#!/usr/bin/env python3
"""Structural guards for timestamped history and stable-ID single deletion."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[2]
main = (root / "harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
header = (root / "harness/MainPage.xaml.h").read_text(encoding="utf-8")
project = (root / "harness/Harness.vcxproj").read_text(encoding="utf-8")
store = (root / "harness/HistoryStore.cpp").read_text(encoding="utf-8")
manifest = (root / "harness/Package.appxmanifest").read_text(encoding="utf-8")
workflow = (root / ".github/workflows/ci.yml").read_text(encoding="utf-8")
version_match = re.search(r'<Identity[^>]*Version="(\d+)\.(\d+)\.(\d+)\.(\d+)"', manifest)
manifest_version = tuple(map(int, version_match.groups())) if version_match else ()

checks = {
    "project compiles HistoryStore.cpp": '<ClCompile Include="HistoryStore.cpp">' in project,
    "page owns HistoryStore": "HistoryStore m_historyStore" in header,
    "load uses v1 plus legacy migration": 'WideToUtf8(d + L"\\\\history.json")' in main
        and 'WideToUtf8(d + L"\\\\history.tsv")' in main,
    "add uses timestamped store": "m_historyStore.add(WideToUtf8(url)" in main,
    "projection formats visit time": "entry.extra = FormatHistoryTimestamp(record.visitedAt)" in main,
    "drawer shows history timestamp": "isDownloads || isHistory" in main,
    "single delete captures stable ID": "m_historyStore.records()[i].id" in main
        and "s->m_historyStore.remove(historyId)" in main,
    "clear paths use store": main.count("m_historyStore.clear()") == 2,
    "legacy TSV is read-only in production": not re.search(
        r"WriteEntries\([^\n]*history\.tsv|ofstream[^\n]*history\.tsv", main),
    "store is network-free": not re.search(r"curl|WinRT|Windows::Web|HttpClient|https://api\.", store),
    "atomic save uses temporary replacement": 'm_finalPath + ".tmp"' in store
        and "replaceFile(tempPath, m_finalPath)" in store,
    "manifest version includes timestamped history delivery": len(manifest_version) == 4
        and manifest_version >= (0, 9, 0, 24),
    "CI compiles and runs host tests": "tests/shell/test_history_store.cpp" in workflow
        and "check_history_wiring.py" in workflow,
}
failed = [name for name, ok in checks.items() if not ok]
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
if failed:
    sys.exit(1)
print("history store wiring checks passed")
