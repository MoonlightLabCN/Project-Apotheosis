from pathlib import Path
import re


header = Path("harness/MainPage.xaml.h").read_text(encoding="utf-8")
source = Path("harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
manifest = Path("harness/Package.appxmanifest").read_text(encoding="utf-8")

for needle in ("void SaveTabs();", "void LoadTabs();"):
    if needle not in header:
        raise SystemExit(f"tab persistence API missing: {needle}")

for needle in (
    'root->SetNamedValue("schema", JsonValue::CreateNumberValue(1))',
    "kMaxPersistedTabs = 12",
    "kMaxPersistedNavEntries = 12",
    "kMaxTabsFileBytes = 96 * 1024",
    "MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING)",
    "JsonObject::Parse",
    "input.read(&payload[0], size)",
    'item->HasKey("nav")',
    "LoadTabs();",
):
    if needle not in source:
        raise SystemExit(f"tab persistence implementation missing: {needle}")

for function in ("FlushCookiesForSuspend", "OpenUrlInBackgroundTab", "OpenUrlInNewTab", "OnNavDone", "RestoreTab", "NewTab", "CloseTab"):
    body_start = source.index(f"void MainPage::{function}(")
    body_end = source.index("\n}\n", body_start)
    if "SaveTabs(" not in source[body_start:body_end]:
        raise SystemExit(f"{function} does not persist tabs")

version = tuple(map(int, re.search(r'Version="(\d+)\.(\d+)\.(\d+)\.(\d+)"', manifest).groups()))
if version < (0, 9, 0, 7):
    raise SystemExit("tab persistence change requires AppX version 0.9.0.7")

print("tab persistence checks passed")
