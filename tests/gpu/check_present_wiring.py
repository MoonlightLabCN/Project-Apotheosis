#!/usr/bin/env python3
"""Source-level guards for the driver/host GPU-present fallback contract."""

from pathlib import Path

root = Path(__file__).resolve().parents[2]
driver = (root / "port/WebCoreDriver.cpp").read_text(encoding="utf-8")
host = (root / "harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
port_header = (root / "port/WebCoreDriver.h").read_bytes()
host_header = (root / "harness/WebCoreDriver.h").read_bytes()

checks = {
    "synchronized C ABI": port_header == host_header,
    "checked present runner": "runGpuPresent(g_gpuPresentFallback" in driver,
    "same-call software fallback": "presentWithSoftwareFallback(" in driver,
    "latched GPU gate": "if (g_gpuActive && g_gpuPresentMode" in driver,
    "explicit context recovery": "g_gpuPresentFallback.reset()" in driver,
    "actual path exported": "int WebCoreGetLastPaintPath()" in driver,
    "host captures actual path": host.count("WebCoreGetLastPaintPath()") >= 12,
    "host applies actual path": host.count("ApplyPaintPath(") >= 14,
    "fallback RGBA never reuses present buffer": "AcquireEngineBufferForFrame(present)" in host,
    "fallback reveals software surface": "GpuPanel->Opacity = present ? 1.0 : 0.0" in host,
    "no stale present-mode blit skip": "if (!present) s->PresentSoftwareFrame" not in host,
}

failed = [name for name, ok in checks.items() if not ok]
for name, ok in checks.items():
    print(f"{'PASS' if ok else 'FAIL'}: {name}")
if failed:
    raise SystemExit(1)
print("GPU present fallback wiring checks passed")
