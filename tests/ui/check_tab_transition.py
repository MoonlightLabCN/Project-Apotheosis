from pathlib import Path
import re


header = Path("harness/MainPage.xaml.h").read_text(encoding="utf-8")
source = Path("harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
manifest = Path("harness/Package.appxmanifest").read_text(encoding="utf-8")

if "void PrepareTabTransition(bool captureCurrent);" not in header:
    raise SystemExit("tab transition helper is not declared")

start = source.index("void MainPage::PrepareTabTransition(bool captureCurrent)")
end = source.index("void MainPage::SaveActiveTab()", start)
helper = source[start:end]
for needle in (
    "EndGesture(GestureEnd::TabSwitch)",
    "HideActionMenu()",
    "HideSuggestions()",
    "DismissKeyboardForOverlay()",
    "CaptureActiveTabSnapshot()",
    "++m_opSeq",
    "m_loadWatchdog->Stop()",
    "SetLoading(false)",
    "CancelPendingFirstNav()",
):
    if needle not in helper:
        raise SystemExit(f"tab transition cleanup missing: {needle}")

for function in ("OpenUrlInNewTab", "NewTab", "RestoreTab"):
    body_start = source.index(f"void MainPage::{function}(")
    body_end = source.index("\n}\n", body_start)
    if "PrepareTabTransition(" not in source[body_start:body_end]:
        raise SystemExit(f"{function} bypasses tab transition cleanup")

close_start = source.index("void MainPage::CloseTab(int i)")
close_end = source.index("\n}\n", close_start)
if "PrepareTabTransition(false)" not in source[close_start:close_end]:
    raise SystemExit("last-tab close bypasses tab transition cleanup")

version = tuple(map(int, re.search(r'Version="(\d+)\.(\d+)\.(\d+)\.(\d+)"', manifest).groups()))
if version < (0, 9, 0, 6):
    raise SystemExit("tab transition change requires AppX version 0.9.0.6")

print("tab transition cleanup checks passed")
