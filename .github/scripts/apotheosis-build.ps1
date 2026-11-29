param([Parameter(Mandatory)][ValidateSet('SQLite','Engine','Driver','Package','Sign')][string]$Mode)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$ProgressPreference = 'SilentlyContinue'
$root = (Get-Location).Path
$toolchain = & .\port\resolve-arm32-toolchain.ps1
$msvc = $toolchain.MSVCRoot
$sdk = $toolchain.SdkRoot
$version = $toolchain.SdkVersion
$sdkTools = "$sdk\bin\$version\x64"
$target = 'C:\vcpkg\installed\arm-uwp'
$hostTools = 'C:\vcpkg\installed\x64-windows\tools\gperf'
$icu = 'C:\icu-arm-uwp'
$build = Join-Path $root 'build-clang-gpu'

$env:INCLUDE = @("$msvc\include", "$sdk\Include\$version\ucrt", "$sdk\Include\$version\shared",
    "$sdk\Include\$version\um", "$sdk\Include\$version\winrt", "$sdk\Include\$version\cppwinrt") -join ';'
$env:LIB = @("$msvc\lib\arm\store", "$msvc\lib\arm", "$sdk\Lib\$version\ucrt\arm", "$sdk\Lib\$version\um\arm") -join ';'
$env:Path = "$msvc\bin\Hostx64\arm;$msvc\bin\Hostx64\x64;$sdkTools;$hostTools;C:\Program Files\LLVM\bin;$env:Path;C:\Program Files\Git\usr\bin"
$env:VSCMD_ARG_TGT_ARCH = 'arm'
$env:WindowsSDKVersion = "$version\"
$env:VCToolsVersion = "$($toolchain.MSVCVersion)"
$env:PYTHONUTF8 = '1'
$env:PYTHONIOENCODING = 'utf-8'
$env:MSYS2_ARG_CONV_EXCL = '/nologo;/EP;/TP'
$env:PKG_CONFIG_PATH = "$target\lib\pkgconfig-none"

if ($Mode -eq 'SQLite') {
    $sqliteVersion = '3510300'
    $sqliteArchive = Join-Path $env:RUNNER_TEMP "sqlite-autoconf-$sqliteVersion.tar.gz"
    curl.exe --fail --silent --show-error --retry 3 --location "https://sqlite.org/2026/sqlite-autoconf-$sqliteVersion.tar.gz" --output $sqliteArchive
    $sqliteHash = '3c6fc2fbbb9d1315ac7903cb76e4f8e55335cc7439558145d550ed4cc29ddfb7dbd9af9c3153409582d56d6ce3550e9cb07462211e1eca58bfff9c6484a9b8de'
    if ((Get-FileHash $sqliteArchive -Algorithm SHA512).Hash -ne $sqliteHash) { throw 'SQLite source digest mismatch' }
    tar -xf $sqliteArchive -C $env:RUNNER_TEMP
    $sqlite = Join-Path $env:RUNNER_TEMP "sqlite-autoconf-$sqliteVersion"
    Copy-Item "$sqlite\sqlite3.h", "$sqlite\sqlite3ext.h" "$target\include" -Force
    & $toolchain.ClExe /nologo /c /O2 /MD /utf-8 /DWINAPI_FAMILY=WINAPI_FAMILY_APP /DSQLITE_OS_WINRT=1 /DSQLITE_OMIT_LOAD_EXTENSION /DSQLITE_ENABLE_FTS5 /DSQLITE_TEMP_STORE=3 "/Fo$sqlite\sqlite3.obj" "$sqlite\sqlite3.c"
    & $toolchain.LibExe /nologo /machine:ARM "/out:$target\lib\sqlite3.lib" "$sqlite\sqlite3.obj"

    return
}

if ($Mode -eq 'Engine') {
    $optionsFile = Join-Path $root 'WebKit\Source\cmake\OptionsWinUWP.cmake'
    $optionsText = Get-Content $optionsFile -Raw
    if ($optionsText.Contains('E:/Apotheosis/angle')) {
        $optionsText.Replace('E:/Apotheosis/angle', (($root -replace '\\','/') + '/angle')) | Set-Content -Encoding utf8 $optionsFile
    }
    foreach ($patchName in 'apotheosis-webkit-jit.patch', 'apotheosis-webkit-runtime.patch', 'apotheosis-webkit-assertions.patch', 'apotheosis-webkit-jit-link.patch') {
        $patch = Join-Path $PSScriptRoot $patchName
        $patchApplied = & {
            $PSNativeCommandUseErrorActionPreference = $false
            git -C WebKit apply --reverse --check $patch 2>$null
            $LASTEXITCODE -eq 0
        }
        if (-not $patchApplied) {
            git -C WebKit apply $patch
        }
    }

    $jscCMake = Join-Path $root 'WebKit\Source\JavaScriptCore\CMakeLists.txt'
    if (-not (Select-String -Path $jscCMake -SimpleMatch 'Apotheosis: stage allocator headers for LLInt' -Quiet)) {
        @'
# Apotheosis: stage allocator headers for LLInt even with the system allocator.
add_dependencies(LLIntSettingsExtractor bmalloc_CopyHeaders)
add_dependencies(LLIntOffsetsExtractor bmalloc_CopyHeaders)
'@ | Add-Content $jscCMake
    }
    $bison = Get-Command win_bison,bison -ErrorAction SilentlyContinue | Select-Object -First 1
    $python = (Get-Command python).Source
    $ninja = (Get-Command ninja).Source
    $ruby = (Get-Command ruby).Source
    $perl = 'C:\Program Files\Git\usr\bin\perl.exe'
    $arguments = @(
        '-S', "$root\WebKit", '-B', $build, '-G', 'Ninja',
        '-DPORT=WinUWP', '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
        '-DCMAKE_NINJA_FORCE_RESPONSE_FILE=ON',
        "-DCMAKE_MAKE_PROGRAM=$ninja", "-DCMAKE_LINKER=$($toolchain.LldLink)",
        "-DCMAKE_TOOLCHAIN_FILE=$root\port\Toolchain-ARM32-UWP-clang.cmake",
        '-DCMAKE_PREFIX_PATH=C:/icu-arm-uwp;C:/vcpkg/installed/arm-uwp',
        '-DICU_ROOT=C:/icu-arm-uwp', '-DOPENSSL_ROOT_DIR=C:/vcpkg/installed/arm-uwp',
        "-DPKG_CONFIG_EXECUTABLE=$root\port\pkg-config-shim.cmd",
        "-DPerl_EXECUTABLE=$perl", "-DPERL_EXECUTABLE=$perl", "-DPython_EXECUTABLE=$python",
        "-DRuby_EXECUTABLE=$ruby", "-DBISON_EXECUTABLE=$($bison.Source)",
        "-DGPERF_EXECUTABLE=$hostTools\gperf.exe",
        '-DENABLE_STATIC_JSC=ON', '-DENABLE_C_LOOP=OFF', '-DENABLE_JIT=ON', '-DAPOTHEOSIS_JIT=ON',
        '-DENABLE_DFG_JIT=OFF', '-DENABLE_FTL_JIT=OFF', '-DENABLE_SAMPLING_PROFILER=OFF',
        '-DUSE_SYSTEM_MALLOC=ON', '-DAPOTHEOSIS_GPU=ON', '-DENABLE_VIDEO=ON'
    )
    cmake @arguments 2>&1 | Tee-Object "$root\configure-winuwp.log"
    cmake --build $build --target WebCore --parallel 2 2>&1 | Tee-Object "$root\build-webkit.log"
    return
}

if ($Mode -eq 'Driver') {
    python .\.github\scripts\apotheosis-driver.py $root 2>&1 | Tee-Object "$root\compile-port.log"
    return
}
if ($Mode -eq 'Package') {
    $env:MSBUILDDISABLENODEREUSE = '1'
    & .\port\build-harness.ps1 -XamlMode Fallback -VCToolsVersion $toolchain.MSVCVersion -EngineBuildDir $build -DriverDir $build -UnsignedPackage
    if ($LASTEXITCODE -ne 0) { throw "Harness build exited with $LASTEXITCODE" }
    return
}

New-Item -ItemType Directory -Path $env:APO_PACKAGE_DIR -Force | Out-Null
[xml]$manifest = Get-Content "$root\harness\Package.appxmanifest" -Raw
$identity = $manifest.Package.Identity
$packageName = "Harness_$($identity.Version)_ARM"
$package = Get-ChildItem "$root\harness" -Recurse -Filter "$packageName.appx" | Select-Object -First 1
if (-not $package) { throw 'MSBuild did not produce the requested AppX' }
$appx = Join-Path $env:APO_PACKAGE_DIR "$packageName.appx"
Copy-Item $package.FullName $appx
$cerFile = Join-Path $env:APO_PACKAGE_DIR "$packageName.cer"
$pfxFile = Join-Path $env:RUNNER_TEMP 'apotheosis-build-key.pfx'
$password = [Convert]::ToHexString([System.Security.Cryptography.RandomNumberGenerator]::GetBytes(32))
$key = [System.Security.Cryptography.RSA]::Create(2048)
try {
    $request = [System.Security.Cryptography.X509Certificates.CertificateRequest]::new(
        [string]$identity.Publisher, $key, [System.Security.Cryptography.HashAlgorithmName]::SHA256,
        [System.Security.Cryptography.RSASignaturePadding]::Pkcs1)
    $request.CertificateExtensions.Add([System.Security.Cryptography.X509Certificates.X509KeyUsageExtension]::new(
        [System.Security.Cryptography.X509Certificates.X509KeyUsageFlags]::DigitalSignature, $true))
    $purposes = [System.Security.Cryptography.OidCollection]::new()
    [void]$purposes.Add([System.Security.Cryptography.Oid]::new('1.3.6.1.5.5.7.3.3'))
    $request.CertificateExtensions.Add([System.Security.Cryptography.X509Certificates.X509EnhancedKeyUsageExtension]::new(
        $purposes, $true))
    $now = [DateTimeOffset]::UtcNow
    $certificate = $request.CreateSelfSigned($now.AddMinutes(-5), $now.AddYears(1))
    try {
        [IO.File]::WriteAllBytes($cerFile, $certificate.Export('Cert'))
        [IO.File]::WriteAllBytes($pfxFile, $certificate.Export('Pfx', $password))
    } finally {
        $certificate.Dispose()
    }
    & "$sdkTools\signtool.exe" sign /fd SHA256 /f $pfxFile /p $password $appx
} finally {
    $key.Dispose()
    Remove-Item -LiteralPath $pfxFile -ErrorAction SilentlyContinue
}
certutil.exe -f -addstore Root $cerFile
& "$sdkTools\signtool.exe" verify /pa /v $appx
& "$sdkTools\makeappx.exe" unpack /p $appx /d "$env:RUNNER_TEMP\apotheosis-unpacked" /o
[xml]$packed = Get-Content "$env:RUNNER_TEMP\apotheosis-unpacked\AppxManifest.xml" -Raw
if ($packed.Package.Identity.ProcessorArchitecture -ne 'arm' -or $packed.Package.Identity.Version -ne $identity.Version) {
    throw 'The built package does not match the requested version and architecture'
}
foreach ($asset in 'cacert.pem', 'public_suffix_list.dat', 'MPL-2.0-PublicSuffixList.txt') {
    if (-not (Test-Path "$env:RUNNER_TEMP\apotheosis-unpacked\$asset" -PathType Leaf)) {
        throw "Missing packaged asset $asset"
    }
}
$payload = Join-Path $env:RUNNER_TEMP 'apotheosis-unpacked\Harness.exe'
$pe = [IO.File]::ReadAllBytes($payload)
$peOffset = [BitConverter]::ToInt32($pe, 0x3c)
if ([BitConverter]::ToUInt16($pe, $peOffset + 4) -ne 0x1c4 -or $pe.Length -lt 10MB) {
    throw 'The package does not contain the ARM32 browser engine and host'
}
Get-FileHash $appx, $cerFile | ForEach-Object { '{0}  {1}' -f $_.Hash.ToLowerInvariant(), (Split-Path $_.Path -Leaf) } |
    Set-Content -Encoding ascii (Join-Path $env:APO_PACKAGE_DIR 'SHA256SUMS.txt')
Write-Host "Verified $packageName.appx, ARM32, $((Get-Item $appx).Length) bytes."
