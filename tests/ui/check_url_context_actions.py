from pathlib import Path
import re
import xml.etree.ElementTree as ET


root = Path(__file__).resolve().parents[2]
xaml = (root / "harness/MainPage.xaml").read_text(encoding="utf-8")
source = (root / "harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
header = (root / "harness/MainPage.xaml.h").read_text(encoding="utf-8")
manifest = (root / "harness/Package.appxmanifest").read_text(encoding="utf-8")

url_box = re.search(r'<TextBox\b[^>]*x:Name="UrlBox"[^>]*/>', xaml, re.S)
if not url_box:
    raise SystemExit("UrlBox not found")
for attribute in ('IsHoldingEnabled="True"',):
    if attribute not in url_box.group(0):
        raise SystemExit(f"UrlBox context gesture missing: {attribute}")

for event, handler in (("Holding", "OnUrlHolding"), ("RightTapped", "OnUrlRightTapped")):
    wire = re.compile(
        rf'UrlBox->AddHandler\(Windows::UI::Xaml::UIElement::{event}Event,\s*'
        rf'ref new Windows::UI::Xaml::Input::{event}EventHandler\(this, &MainPage::{handler}\), true\);'
    )
    if not wire.search(source):
        raise SystemExit(f"constructor does not wire handled {event}")

constructor = source[source.index("MainPage::MainPage()"):source.index("void MainPage::OnUrlHolding(")]
if constructor.count("&MainPage::OnUrlHolding") != 1 or constructor.count("&MainPage::OnUrlRightTapped") != 1:
    raise SystemExit("address gestures must be registered exactly once with handledEventsToo")

for needle in (
    "void MainPage::OnUrlHolding(",
    "void MainPage::OnUrlRightTapped(",
    "void MainPage::ShowUrlContextMenu(",
    "void MainPage::OnUrlPasteAndGo(",
    "void MainPage::OnUrlCopy(",
    "AddressContextActions::TrimClipboardAddress(",
    "m_urlContextUrl = UrlBox->Text ? std::wstring(UrlBox->Text->Data()) : std::wstring();",
    "CommitUrlNavigation(ref new String(trimmed.c_str()))",
    "Clipboard::GetContent()->GetTextAsync()->GetResults()",
    "Clipboard::SetContent(",
    "data->SetText(ref new String(m_urlContextUrl.c_str()));",
    'L8(L"粘贴并前往", L"Paste and go")',
    'L8(L"复制网址", L"Copy URL")',
):
    if needle not in source:
        raise SystemExit(f"address context action missing: {needle}")

for needle in ("OnUrlHolding(", "OnUrlRightTapped(", "ShowUrlContextMenu(", "OnUrlPasteAndGo(", "OnUrlCopy("):
    if needle not in header:
        raise SystemExit(f"address context declaration missing: {needle}")

back = source[source.index("void MainPage::OnHardwareBack("):]
flyout_back = back.index("m_urlContextFlyout->IsOpen")
browser_back = back.index("if (m_navIndex > 0)")
if flyout_back > browser_back:
    raise SystemExit("hardware Back must close the URL context menu before browser Back")

version = tuple(map(int, re.search(r'<Identity[^>]*Version="(\d+)\.(\d+)\.(\d+)\.(\d+)"', manifest, re.S).groups()))
if version < (0, 9, 0, 12):
    raise SystemExit("URL context actions require AppX version 0.9.0.12")

ET.parse(root / "harness/MainPage.xaml")
ET.parse(root / "harness/Package.appxmanifest")
print("URL context action checks passed")
