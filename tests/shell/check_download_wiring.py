#!/usr/bin/env python3
"""Structural guards for first-stage download retry/state persistence."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[2]
main = (root / "harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
header = (root / "harness/MainPage.xaml.h").read_text(encoding="utf-8")
project = (root / "harness/Harness.vcxproj").read_text(encoding="utf-8")
driver = (root / "port/WebCoreDriver.cpp").read_text(encoding="utf-8")
abi_port = (root / "port/WebCoreDriver.h").read_text(encoding="utf-8")
abi_host = (root / "harness/WebCoreDriver.h").read_text(encoding="utf-8")
manifest = (root / "harness/Package.appxmanifest").read_text(encoding="utf-8")
workflow = (root / ".github/workflows/ci.yml").read_text(encoding="utf-8")
version_match = re.search(r'<Identity[^>]*Version="(\d+)\.(\d+)\.(\d+)\.(\d+)"', manifest)
manifest_version = tuple(map(int, version_match.groups())) if version_match else ()

checks = {
    "project compiles DownloadState.cpp": '<ClCompile Include="DownloadState.cpp">' in project,
    "page owns download state machine": "DownloadStateMachine m_downloadStore" in header,
    "load persists JSON or migrates legacy TSV": 'd + L"\\\\downloads.json"' in main
        and 'ReadEntries(d + L"\\\\downloads.tsv")' in main,
    "interrupted active records become failed": "m_downloadStore.recoverInterrupted(now)" in main,
    "save uses bounded atomic replacement": 'finalPath + L".tmp"' in main
        and "MoveFileExW(tempPath.c_str(), finalPath.c_str(), MOVEFILE_REPLACE_EXISTING)" in main
        and "payload.size() > 256 * 1024" in main,
    "start persists Active state": "m_downloadStore.start(ToUtf8(url), WideToUtf8(filename), now, retryId)" in main,
    "completion persists Completed/Failed": "m_downloadStore.complete(downloadId, length, now)" in main
        and "m_downloadStore.fail(downloadId, code, now)" in main,
    "retry UI calls stable-ID retry": "s->RetryDownload(id)" in main
        and "StartDownload(ref new String(Utf8ToWide(record->url).c_str()), Utf8ToWide(record->filename), false, id)" in main,
    "retry uses fresh filename and same record ID": "Utf8ToWide(record->filename), false, id" in main,
    "clear uses state machine": "m_downloadStore.clear(); RefreshDownloadProjection(); SaveDownloads()" in main,
    "normal downloads preserve partial files": "WebCoreDownloadEx(transferUrl.c_str(), WideToUtf8(output).c_str(), previewPdf ? 0 : 1)" in main,
    "legacy wrapper still cleans partial files": "return WebCoreDownloadEx(url, outPath, 0);" in driver,
    "driver guards partial cleanup": driver.count("if (!preservePartial) _wremove(partPath.c_str());") == 4,
    "C ABI headers identical": abi_port.replace("\r\n", "\n") == abi_host.replace("\r\n", "\n"),
    "legacy TSV is read-only in production": not re.search(
        r"WriteEntries\([^\n]*downloads\.tsv|ofstream[^\n]*downloads\.tsv", main),
    "manifest version includes download retry delivery": len(manifest_version) == 4
        and manifest_version >= (0, 9, 0, 25),
    "CI compiles and runs host tests": "tests/shell/test_download_state.cpp" in workflow
        and "check_download_wiring.py" in workflow,
}
failed = [name for name, ok in checks.items() if not ok]
for name, ok in checks.items():
    print(("PASS" if ok else "FAIL") + ": " + name)
if failed:
    sys.exit(1)
print("download retry/state wiring checks passed")
