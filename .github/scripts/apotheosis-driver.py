"""Compile the application port with the freshly configured WebCore flags."""

import ctypes
from ctypes import wintypes
import json
from pathlib import Path
import subprocess
import sys

SOURCES = (
    "WebCoreDriver", "PortPerfLog", "PortFrameBudget", "PortPlatformStrategies", "LoadingFrameLoaderClient", "PortNetworkStorageSession",
    "PortChromeClient", "PortWebSocket", "PortUIBridge", "PortSQLiteAppContainer", "PortStorage",
    "PortSocketStreamHandle", "PortAudioOutput", "PortMediaAudio", "webcore-driver-stubs",
    "stubs-crypto", "stubs-pasteboard", "stubs-network", "stubs-ax", "stubs-other", "stubs-loader",
)


def split_windows_command(command):
    convert = ctypes.windll.shell32.CommandLineToArgvW
    convert.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(ctypes.c_int)]
    convert.restype = ctypes.POINTER(wintypes.LPWSTR)
    free = ctypes.windll.kernel32.LocalFree
    free.argtypes = [wintypes.HLOCAL]
    free.restype = wintypes.HLOCAL
    size = ctypes.c_int()
    arguments = convert(command, ctypes.byref(size))
    if not arguments:
        raise ctypes.WinError()
    try:
        return [arguments[i] for i in range(size.value)]
    finally:
        free(ctypes.cast(arguments, wintypes.HLOCAL))


def main():
    root = Path(sys.argv[1]).resolve()
    build = root / "build-clang-gpu"
    source_dir = root / "port"
    commands = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    entry = next(entry for entry in commands
                 if "WebCore.dir" in entry["command"] and "UnifiedSource" in entry["file"]
                 and entry["file"].endswith(".cpp"))
    compiler, *original = split_windows_command(entry["command"])
    flags = [flag for flag in original if flag not in ("-c", "--", "/showIncludes", entry["file"])
             and not flag.startswith(("/Fo", "/Fd", "/Yu", "/Yc", "/Fp"))
             and not (flag.startswith("/FI") and Path(flag[3:]).name == "cmake_pch.hxx")]
    flags = [flag for flag in flags if Path(flag).name != Path(entry["file"]).name]
    if any(flag.startswith("@") for flag in flags):
        raise ValueError("The WebCore compile database contains an unexpanded response file")

    webkit = root / "WebKit/Source/WebKitLegacy"
    for include in (webkit, webkit / "WebCoreSupport", webkit / "Storage", root / "angle/include",
                    build / "bmalloc/Headers"):
        flags.append(f"-I{include}")
    flags.extend(("-DWK_WINUWP_JIT=1", "-Wno-unused-command-line-argument"))

    objects = []
    for source in SOURCES:
        obj = build / f"{source}.gpu.obj"
        command = [*flags, f"/Fo{obj}", "-c", "--", str(source_dir / f"{source}.cpp")]
        if source == "PortSQLiteAppContainer":
            command.insert(0, "-DAPOTHEOSIS_SQLITE_WINRT=1")
        response = build / "apotheosis-driver.rsp"
        response.write_text(subprocess.list2cmdline(command), encoding="utf-8")
        print(f"Compiling {source}.cpp", flush=True)
        subprocess.run([compiler, f"@{response}"], cwd=entry["directory"], check=True)
        objects.append(str(obj))

    llvm_lib = Path(compiler).with_name("llvm-lib.exe")
    library = build / "WebCoreDriver-gpu.lib"
    subprocess.run([str(llvm_lib), f"/OUT:{library}", *objects], check=True)


if __name__ == "__main__":
    main()
