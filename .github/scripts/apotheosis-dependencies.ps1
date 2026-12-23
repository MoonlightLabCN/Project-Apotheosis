$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$ProgressPreference = 'SilentlyContinue'
$root = (Get-Location).Path
$vcpkg = 'C:\vcpkg'
if (-not (Test-Path "$vcpkg\.git")) {
    git clone --no-checkout --filter=blob:none https://github.com/microsoft/vcpkg.git $vcpkg
}
git -C $vcpkg fetch --depth 1 origin $env:APO_VCPKG_COMMIT
git -C $vcpkg checkout --detach $env:APO_VCPKG_COMMIT
& "$vcpkg\bootstrap-vcpkg.bat" -disableMetrics
$ports = @('cairo[fontconfig]', 'fontconfig', 'harfbuzz', 'icu', 'freetype', 'libjpeg-turbo', 'libpng', 'libwebp',
    'libxml2', 'sqlite3', 'curl[openssl,http2]', 'openssl', 'zlib', 'bzip2', 'brotli', 'gperf', 'pixman', 'expat')
& "$vcpkg\vcpkg.exe" install --classic --triplet x64-windows --clean-after-build @ports
python -m pip install --disable-pip-version-check pefile==2024.8.26

$baseline = Join-Path $env:RUNNER_TEMP 'apotheosis-v0.8.0.6.appx'
curl.exe --fail --silent --show-error --retry 3 --location 'https://github.com/MoonlightLabCN/Project-Apotheosis/releases/download/v0.8.0.6/Harness_0.8.0.6_ARM.appx' --output $baseline
if ((Get-FileHash $baseline).Hash -ne 'd20ea1d9c98d2231e3c67a71f16164a0adc0040deb739cc3ece9a2e5fce16ab2') {
    throw 'The reference AppX SHA-256 is incorrect.'
}
$tc = & .\port\resolve-arm32-toolchain.ps1 -Quiet
python .\.github\scripts\apotheosis-runtime.py $baseline $root $tc.LibExe

if (-not (Get-Command win_bison -ErrorAction SilentlyContinue) -and -not (Get-Command bison -ErrorAction SilentlyContinue)) {
    choco install winflexbison3 --yes --no-progress
}
