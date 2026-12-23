param([Parameter(Mandatory)][ValidateSet('SQLite','Engine','Driver','Package','Sign')][string]$Mode)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$ProgressPreference = 'SilentlyContinue'
$root = (Get-Location).Path
$toolchain = & .\port\resolve-arm32-toolchain.ps1 -Strict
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
        git -C WebKit apply --reverse --check $patch
        if ($LASTEXITCODE -ne 0) {
            throw "Required WebKit patch is not applied exactly once: $patchName"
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
    if ($env:APO_CACHE_KEY) {
        Set-Content -Encoding ascii -NoNewline (Join-Path $build 'apotheosis-cache-key.txt') $env:APO_CACHE_KEY
    }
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
$certificate = $null
$key = $null
$signingType = 'test-signed'
$persistentSigning = -not [string]::IsNullOrWhiteSpace($env:APO_SIGNING_PFX_BASE64)
try {
    if ($persistentSigning) {
        if ([string]::IsNullOrWhiteSpace($env:APO_SIGNING_PASSWORD)) {
            throw 'APO_SIGNING_PASSWORD is required with APO_SIGNING_PFX_BASE64.'
        }
        [IO.File]::WriteAllBytes($pfxFile, [Convert]::FromBase64String($env:APO_SIGNING_PFX_BASE64))
        $password = $env:APO_SIGNING_PASSWORD
        $certificate = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new(
            $pfxFile, $password, [System.Security.Cryptography.X509Certificates.X509KeyStorageFlags]::Exportable)
        if (-not $certificate.HasPrivateKey) {
            throw 'Persistent signing certificate does not contain a private key.'
        }
        if ($certificate.Subject -ne [string]$identity.Publisher) {
            throw "Signing certificate subject '$($certificate.Subject)' does not match manifest Publisher '$($identity.Publisher)'."
        }
        [IO.File]::WriteAllBytes($cerFile, $certificate.Export('Cert'))
        $signingType = 'persistent'
    } else {
        $password = [Convert]::ToHexString([System.Security.Cryptography.RandomNumberGenerator]::GetBytes(32))
        $key = [System.Security.Cryptography.RSA]::Create(2048)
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
        [IO.File]::WriteAllBytes($cerFile, $certificate.Export('Cert'))
        [IO.File]::WriteAllBytes($pfxFile, $certificate.Export('Pfx', $password))
    }
    $signArguments = @('sign', '/fd', 'SHA256', '/f', $pfxFile, '/p', $password)
    if (-not [string]::IsNullOrWhiteSpace($env:APO_TIMESTAMP_URL)) {
        $signArguments += @('/tr', $env:APO_TIMESTAMP_URL, '/td', 'SHA256')
    }
    $signArguments += $appx
    & "$sdkTools\signtool.exe" @signArguments
    if ($LASTEXITCODE -ne 0) { throw "SignTool failed with $LASTEXITCODE" }
} finally {
    if ($certificate) { $certificate.Dispose() }
    if ($key) { $key.Dispose() }
    Remove-Item -LiteralPath $pfxFile -ErrorAction SilentlyContinue
}
certutil.exe -f -addstore Root $cerFile
& "$sdkTools\signtool.exe" verify /pa /v $appx
if ($LASTEXITCODE -ne 0) { throw "SignTool verification failed with $LASTEXITCODE" }
$unpacked = Join-Path $env:RUNNER_TEMP 'apotheosis-unpacked'
if (Test-Path $unpacked) { Remove-Item -LiteralPath $unpacked -Recurse -Force }
& "$sdkTools\makeappx.exe" unpack /p $appx /d $unpacked /o
if ($LASTEXITCODE -ne 0) { throw "MakeAppx unpack failed with $LASTEXITCODE" }
[xml]$packed = Get-Content "$unpacked\AppxManifest.xml" -Raw
if ($packed.Package.Identity.Name -ne $identity.Name -or
    $packed.Package.Identity.Publisher -ne $identity.Publisher -or
    $packed.Package.Identity.ProcessorArchitecture -ne 'arm' -or
    $packed.Package.Identity.Version -ne $identity.Version) {
    throw 'The packed package identity does not match the source manifest.'
}
$phone = $packed.SelectSingleNode("//*[local-name()='PhoneIdentity']")
$sourcePhone = $manifest.SelectSingleNode("//*[local-name()='PhoneIdentity']")
if (-not $phone -or -not $sourcePhone -or
    $phone.PhoneProductId -ne $sourcePhone.PhoneProductId -or
    $phone.PhonePublisherId -ne $sourcePhone.PhonePublisherId) {
    throw 'The packed phone identity does not match the source manifest.'
}
$targetFamily = $packed.SelectSingleNode("//*[local-name()='TargetDeviceFamily']")
$sourceFamily = $manifest.SelectSingleNode("//*[local-name()='TargetDeviceFamily']")
if (-not $targetFamily -or $targetFamily.MinVersion -ne $sourceFamily.MinVersion) {
    throw 'The packed minimum OS version does not match the source manifest.'
}
$vclibs = $packed.SelectSingleNode("//*[local-name()='PackageDependency' and @Name='Microsoft.VCLibs.140.00']")
if (-not $vclibs -or $vclibs.Publisher -ne 'CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US') {
    throw 'The required ARM VCLibs dependency is missing or changed.'
}
# WebCoreDriver is statically linked into Harness.exe; the GPU DLL is intentionally not packaged.
foreach ($asset in 'cacert.pem', 'public_suffix_list.dat', 'MPL-2.0-PublicSuffixList.txt') {
    if (-not (Test-Path "$unpacked\$asset" -PathType Leaf)) {
        throw "Missing packaged asset $asset"
    }
}
$payloads = @(Get-ChildItem -LiteralPath $unpacked -Recurse -File | Where-Object { $_.Extension -in '.exe', '.dll' })
if (-not $payloads.Count) { throw 'The package contains no executable payloads.' }
foreach ($payload in $payloads) {
    $pe = [IO.File]::ReadAllBytes($payload.FullName)
    if ($pe.Length -lt 64) { throw "Invalid PE payload: $($payload.Name)" }
    $peOffset = [BitConverter]::ToInt32($pe, 0x3c)
    if ($peOffset -lt 0 -or $peOffset + 6 -gt $pe.Length -or [BitConverter]::ToUInt16($pe, $peOffset + 4) -ne 0x1c4) {
        throw "Non-ARM32 PE payload: $($payload.Name)"
    }
}
if ((Get-Item "$unpacked\Harness.exe").Length -lt 10MB) {
    throw 'The package does not contain the full ARM32 browser host.'
}
$publicCertificate = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new($cerFile)
$certificateHash = [Convert]::ToHexString([System.Security.Cryptography.SHA256]::HashData($publicCertificate.RawData)).ToLowerInvariant()
$publicCertificate.Dispose()
Set-Content -Encoding ascii (Join-Path $env:APO_PACKAGE_DIR 'signing-type.txt') $signingType
Set-Content -Encoding ascii (Join-Path $env:APO_PACKAGE_DIR 'certificate-sha256.txt') $certificateHash
$vclibsSource = Join-Path $env:RUNNER_TEMP 'apotheosis-vclibs\Microsoft.VCLibs.arm.14.00.appx'
if (-not (Test-Path $vclibsSource -PathType Leaf)) { throw 'Verified ARM VCLibs dependency was not staged.' }
Copy-Item $vclibsSource (Join-Path $env:APO_PACKAGE_DIR 'Microsoft.VCLibs.arm.14.00.appx')
$vclibsProvenance = Join-Path $env:RUNNER_TEMP 'apotheosis-vclibs\provenance.json'
if (Test-Path $vclibsProvenance) { Copy-Item $vclibsProvenance (Join-Path $env:APO_PACKAGE_DIR 'vclibs-provenance.json') }
$networkProvenance = Join-Path $env:RUNNER_TEMP 'apotheosis-network-runtime.json'
if (-not (Test-Path $networkProvenance -PathType Leaf)) { throw 'Network runtime provenance was not generated.' }
Copy-Item $networkProvenance (Join-Path $env:APO_PACKAGE_DIR 'network-runtime-provenance.json')
$installNotes = @"
Apotheosis $($identity.Version) ARM32 preview
Signing: $signingType
Certificate SHA-256: $certificateHash
Network runtime provenance: network-runtime-provenance.json

Install the AppX together with Microsoft.VCLibs.arm.14.00.appx when the device does not already have the dependency.
Test-signed packages require trusting the included public certificate on the device and may not upgrade an existing differently-signed installation.
This package was built and verified in CI. Lumia runtime, GPU/JIT, website, media, input, and upgrade behavior still require device validation.
"@
Set-Content -Encoding utf8 (Join-Path $env:APO_PACKAGE_DIR 'INSTALL.txt') $installNotes
$metadata = [ordered]@{
    version = $identity.Version
    commit = $env:GITHUB_SHA
    run_id = $env:GITHUB_RUN_ID
    signing_type = $signingType
    certificate_sha256 = $certificateHash
    appx_sha256 = (Get-FileHash $appx -Algorithm SHA256).Hash.ToLowerInvariant()
    architecture = 'arm'
    msvc = $toolchain.MSVCVersion
    sdk = $toolchain.SdkVersion
    clang_cl = (& $toolchain.ClangCl --version | Select-Object -First 1)
    lld_link = (& $toolchain.LldLink --version | Select-Object -First 1)
}
$metadata | ConvertTo-Json | Set-Content -Encoding utf8 (Join-Path $env:APO_PACKAGE_DIR 'build-metadata.json')
Get-ChildItem -LiteralPath $env:APO_PACKAGE_DIR -File | Where-Object { $_.Name -ne 'SHA256SUMS.txt' } | Sort-Object Name |
    ForEach-Object { '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant(), $_.Name } |
    Set-Content -Encoding ascii (Join-Path $env:APO_PACKAGE_DIR 'SHA256SUMS.txt')
Write-Host "Verified $packageName.appx, ARM32, $signingType, $((Get-Item $appx).Length) bytes."
