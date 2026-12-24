from pathlib import Path
import re


header = Path("harness/MainPage.xaml.h").read_text(encoding="utf-8")
source = Path("harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
manifest = Path("harness/Package.appxmanifest").read_text(encoding="utf-8")

for needle in (
    "unsigned long long id { 0 };",
    "unsigned long long m_nextTabId { 1 };",
    "int FindTabIndexById(unsigned long long id) const;",
    "const unsigned long long tabId = m_tabs[idx].id;",
    "const int idx = s->FindTabIndexById(tabId);",
    "[self, tabId = t.id]",
):
    if needle not in header + source:
        raise SystemExit(f"stable tab identity missing: {needle}")

creations = re.findall(r"\bTab\s+[A-Za-z_][A-Za-z0-9_]*\s*;", source)
if len(creations) != 6:
    raise SystemExit(f"expected 6 tab creation sites, found {len(creations)}")
if source.count("t.id = m_nextTabId++;") + source.count("tab.id = m_nextTabId++;") != 6:
    raise SystemExit("every tab creation site must assign a stable id")

version = tuple(map(int, re.search(r'Version="(\d+)\.(\d+)\.(\d+)\.(\d+)"', manifest).groups()))
if version < (0, 9, 0, 5):
    raise SystemExit("tab identity change requires AppX version 0.9.0.5")

print("stable tab identity checks passed")
