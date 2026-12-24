#!/usr/bin/env python3
"""Guard the ARM32 DataIC profile-register fix in the pinned WebKit patch."""

from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parents[2]
PATCH = ROOT / ".github/scripts/apotheosis-webkit-jit.patch"


def fail(message: str) -> None:
    print(f"FAIL: {message}", file=sys.stderr)
    raise SystemExit(1)


def main() -> None:
    text = PATCH.read_text(encoding="utf-8")
    sections = re.split(r"(?m)^diff --git ", text)
    baseline = next((s for s in sections if s.startswith("a/Source/JavaScriptCore/jit/BaselineJITRegisters.h ")), "")
    access = next((s for s in sections if s.startswith("a/Source/JavaScriptCore/jit/JITPropertyAccess.cpp ")), "")

    if not baseline or not access:
        fail("missing BaselineJITRegisters.h or JITPropertyAccess.cpp patch section")

    get_by_val = baseline.split("namespace GetByVal {", 1)
    if len(get_by_val) != 2:
        fail("missing GetByVal register section")
    get_by_val = get_by_val[1].split("\n}", 1)[0]
    for needle in (
        "defined(WK_WINUWP) && CPU(ARM_THUMB2)",
        "profileGPR { GPRInfo::metadataTableRegister }",
        "noOverlap(baseJSR, propertyJSR, propertyCacheGPR, profileGPR, GPRInfo::handlerGPR)",
    ):
        if needle not in get_by_val:
            fail(f"GetByVal fix missing: {needle}")

    for function in ("emit_op_get_by_val", "emit_op_in_by_val"):
        marker = f"void JIT::{function}("
        if marker not in access:
            fail(f"missing {function} patch hunk")
        body = access.split(marker, 1)[1].split("\n}", 1)[0]
        if "emitMaterializeMetadataAndConstantPoolRegisters();" not in body:
            fail(f"{function} does not rematerialize ARMv7 metadata after DataIC")
        if "defined(WK_WINUWP) && CPU(ARM_THUMB2)" not in body:
            fail(f"{function} metadata restoration is not WK_WINUWP-guarded")

    for function in ("generateGetByValSlowCase", "emitSlow_op_in_by_val"):
        marker = f"void JIT::{function}("
        if marker not in access:
            fail(f"missing {function} patch hunk")
        body = access.split(marker, 1)[1].split("\n}", 1)[0]
        if "emitMaterializeMetadataAndConstantPoolRegisters();" not in body:
            fail(f"{function} does not restore ARMv7 metadata after the slow thunk")
        if "defined(WK_WINUWP) && CPU(ARM_THUMB2)" not in body:
            fail(f"{function} slow-return restoration is not WK_WINUWP-guarded")

    print("PASS: ARM32 GetByVal/InByVal DataIC profile registers avoid handlerGPR")
    print("PASS: GetByVal/InByVal rematerialize metadata before slow-case resume")
    print("PASS: GetByVal/InByVal slow returns rematerialize metadata after the thunk")


if __name__ == "__main__":
    main()
