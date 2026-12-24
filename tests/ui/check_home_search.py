from pathlib import Path
import re


source = Path("harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
manifest = Path("harness/Package.appxmanifest").read_text(encoding="utf-8")

for needle in (
    "href='about:search'",
    "@media(prefers-color-scheme:dark)",
    'if (wurl == L"about:search")',
    "UrlBox->Focus(Windows::UI::Xaml::FocusState::Programmatic)",
    "UrlBox->SelectAll()",
):
    if needle not in source:
        raise SystemExit(f"home search entry missing: {needle}")

navigation = source.index("void MainPage::NavigateTo(")
search = source.index('if (wurl == L"about:search")', navigation)
if search > source.index("SignalNavigationCancellation();", navigation):
    raise SystemExit("about:search must be handled before navigation side effects")

version = tuple(map(int, re.search(r'Version="(\d+)\.(\d+)\.(\d+)\.(\d+)"', manifest).groups()))
if version < (0, 9, 0, 8):
    raise SystemExit("home search entry requires AppX version 0.9.0.8")

print("home search entry checks passed")
