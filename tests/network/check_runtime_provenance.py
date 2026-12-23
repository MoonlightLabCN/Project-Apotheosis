from pathlib import Path


runtime = Path(".github/scripts/apotheosis-runtime.py").read_text(encoding="utf-8")
sign = Path(".github/scripts/apotheosis-sign-package.ps1").read_text(encoding="utf-8")

for needle in (
    "apotheosis-network-runtime.json",
    "source_appx_sha256",
    "hashlib.sha256(Path(appx).read_bytes()).hexdigest()",
    "provenance[\"dlls\"][dll] = describe_binary(binary)",
    "provenance[\"nghttp2_present\"]",
):
    if needle not in runtime:
        raise SystemExit(f"network runtime provenance missing: {needle}")

if "network-runtime-provenance.json" not in sign:
    raise SystemExit("network runtime provenance is not included in the package")

compile(runtime, ".github/scripts/apotheosis-runtime.py", "exec")
print("network runtime provenance checks passed")
