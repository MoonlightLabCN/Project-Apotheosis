from pathlib import Path


source = Path("harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
start = source.index("static std::string MakeErrorHtml")
end = source.index("// 设置:搜索引擎前缀", start)
block = source[start:end]

required = (
    "HtmlEscape(url.substr(0, 2048))",
    "HtmlEscape(err ? std::string(err).substr(0, 1024) : std::string())",
    "Content-Security-Policy",
    "default-src 'none'",
    "name='viewport'",
)
for needle in required:
    if needle not in block:
        raise SystemExit(f"error-page hardening missing: {needle}")

if "+ url +" in block or "+ e +" in block:
    raise SystemExit("raw dynamic value is still concatenated into error-page HTML")

print("trusted error-page hardening present")
