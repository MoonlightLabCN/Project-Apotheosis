from pathlib import Path


script = Path(".github/scripts/apotheosis-sign-package.ps1").read_text(encoding="utf-8")
persistent_start = script.index("if ($persistentSigning)")
persistent_end = script.index("} else {", persistent_start)
persistent = script[persistent_start:persistent_end]

for needle in (
    "if (-not $certificate.HasPrivateKey)",
    "[IO.File]::WriteAllBytes($cerFile, $certificate.Export('Cert'))",
):
    if needle not in persistent:
        raise SystemExit(f"persistent signing path missing: {needle}")

if "Remove-Item -LiteralPath $pfxFile" not in script:
    raise SystemExit("temporary PFX is not removed")
if "certutil.exe -f -addstore Root $cerFile" not in script:
    raise SystemExit("public certificate trust step is missing")
if "[System.Security.Cryptography.X509Certificates.X509KeyUsageFlags]::DigitalSignature" not in script:
    raise SystemExit("ephemeral signing uses the wrong X509KeyUsageFlags namespace")
if "'WebCoreDriver-gpu.dll'" in script:
    raise SystemExit("statically linked WebCoreDriver must not be required as a packaged DLL")
if 'Get-Item "$unpacked\\Harness.exe"' not in script:
    raise SystemExit("full static browser host size check is missing")

print("signing path checks passed")
