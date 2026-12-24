#!/usr/bin/env python3
"""Structural guards for all-or-error file selection and staging lifetime."""

from pathlib import Path

root = Path(__file__).resolve().parents[2]
main = (root / "harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
header = (root / "harness/MainPage.xaml.h").read_text(encoding="utf-8")
project = (root / "harness/Harness.vcxproj").read_text(encoding="utf-8")
workflow = (root / ".github/workflows/ci.yml").read_text(encoding="utf-8")


def function_body(source, name):
    start = source.find(f"void MainPage::{name}(")
    if start < 0:
        return ""
    opening = source.find("{", start)
    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening:index + 1]
    return ""


chooser = function_body(main, "ShowFileChooser")
cleanup = function_body(main, "CleanupUploadStaging")
invalidate = function_body(main, "InvalidateUploadStaging")
sweep = function_body(main, "SweepUploadStagingFolder")

checks = {
    "page owns staging registry": "UploadStagingPolicy::Registry m_uploadStaging" in header,
    "project includes staging policy": '<ClInclude Include="UploadStagingPolicy.h" />' in project,
    "chooser uses ordered batch": "SelectionBatch" in chooser and "SetExpectedCount(files->Size)" in chooser,
    "chooser does not append partial paths": "paths->push_back" not in chooser,
    "successful batch registers every path": "m_uploadStaging.TryAdd(snapshot.copies" in chooser,
    "engine consumption marks dispatched paths": "m_uploadStaging.MarkDispatched(path.path" in chooser,
    "copy errors delete staged copies and cancel": "DeleteUploadCopies(snapshot.copies)" in chooser
        and "Could not copy selected files; nothing was uploaded" in chooser,
    "staging-full errors delete staged copies and cancel": "Upload staging is full; nothing was uploaded" in chooser,
    "selection count is bounded before copying": "files->Size > UploadStagingPolicy::MaxStagedFiles" in chooser,
    "session invalidation advances generation": "++m_uploadGeneration" in invalidate
        and "m_uploadRequestId = 0" in invalidate,
    "cleanup deletes expired registry paths": "m_uploadStaging.Cleanup(m_uploadGeneration" in cleanup
        and "DeleteUploadCopies" in cleanup,
    "orphan sweep is bounded": "++scanned > 128" in sweep and "RetentionMs" in sweep,
    "orphan sweep protects registered paths": "m_uploadStaging.Contains(path)" in sweep,
    "navigation invalidates staging": "InvalidateUploadStaging();" in function_body(main, "NavigateTo"),
    "PDF session invalidates staging": "InvalidateUploadStaging();" in function_body(main, "ShowPdf"),
    "startup sweeps old staging": "CleanupUploadStaging(true);" in main,
    "foreground resume sweeps expired staging": "if (e->Visible) { CleanupUploadStaging(true); StartLiveMode(); }" in main,
    "CI runs staging tests": "tests/shell/test_upload_staging_policy.cpp" in workflow
        and "check_upload_staging_wiring.py" in workflow,
}

failed = [name for name, passed in checks.items() if not passed]
for name in failed:
    print(f"FAIL: {name}")
if failed:
    raise SystemExit(1)
print("upload staging wiring passed")
