#!/usr/bin/env python3
"""Source-level guards for opt-in frame-budget driver and build wiring."""

from pathlib import Path

root = Path(__file__).resolve().parents[2]
driver = (root / "port/WebCoreDriver.cpp").read_text(encoding="utf-8")
build_inputs = [
    root / "port/link-driver.ps1",
    root / "port/link-driver-jit.ps1",
    root / "port/link-driver-gpu.ps1",
    root / ".github/scripts/apotheosis-driver.py",
]

checks = {
    "engine-thread CPU clock": "GetThreadTimes(GetCurrentThread()" in driver,
    "frame recording is opt-in": "const bool framePerf = g_perfLog.enabled();" in driver,
    "successful frame records actual renderer": "g_perfLog.recordFrame(renderedPath" in driver,
    "throttled frame counts as drop": "WebCorePort::presentRequested();   // throttled: comes back as the next allowed wake\n            recordDroppedFrame();" in driver,
    "paint failure counts as drop": "} else {\n            recordDroppedFrame();\n        }\n    }\n    // Apotheosis (event-driven present): belt and braces" in driver,
    "all driver builds include frame budget": all("PortFrameBudget" in path.read_text(encoding="utf-8") for path in build_inputs),
}

failed = [name for name, ok in checks.items() if not ok]
for name, ok in checks.items():
    print(f"{'PASS' if ok else 'FAIL'}: {name}")
if failed:
    raise SystemExit(1)
print("frame budget wiring checks passed")
