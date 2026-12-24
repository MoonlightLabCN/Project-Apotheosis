#!/usr/bin/env python3
"""Keep the installed update checker on the tested canonical policy."""

from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = (root / "harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
policy = (root / "harness/UpdatePolicy.h").read_text(encoding="utf-8")
project = (root / "harness/Harness.vcxproj").read_text(encoding="utf-8")

checks = {
    "production uses canonical latest endpoint":
        "WebCoreDownload(UpdatePolicy::LatestReleasesUrl, jsonPath.c_str())" in source,
    "production parses complete stable payload":
        "UpdatePolicy::ParseLatestRelease(body, latest)" in source,
    "production compares four-part versions":
        "UpdatePolicy::IsNewer(latest.version, current)" in source,
    "canonical endpoint excludes previews":
        "/repos/MoonlightLabCN/Project-Apotheosis/releases/latest" in policy,
    "legacy owner endpoint removed":
        "Jimmyxiao2009/Project-Apotheosis" not in source,
    "permissive dotted parser removed":
        "ParseDottedVersion" not in source,
    "policy header included in VS project":
        '<ClInclude Include="UpdatePolicy.h" />' in project,
}

failed = [name for name, passed in checks.items() if not passed]
for name in failed:
    print(f"FAIL: {name}")
if failed:
    raise SystemExit(1)
print("update checker wiring passed")
