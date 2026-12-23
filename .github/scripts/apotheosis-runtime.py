"""Restore the published ARM32 runtime and reconstruct its import libraries."""

from pathlib import Path
import hashlib
import json
import os
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import pefile


DLLS = {
    "brotlicommon.dll": "brotlicommon",
    "brotlidec.dll": "brotlidec",
    "bz2.dll": "bz2",
    "libexpat.dll": "libexpat",
    "z.dll": "z",
    "libpng16.dll": "libpng16",
    "freetype.dll": "freetype",
    "pixman-1-0.dll": "pixman-1",
    "fontconfig-1.dll": "fontconfig",
    "cairo-2.dll": "cairo",
    "harfbuzz.dll": "harfbuzz",
    "jpeg62.dll": "jpeg",
    "libsharpyuv.dll": "libsharpyuv",
    "libwebp.dll": "libwebp",
    "libwebpdemux.dll": "libwebpdemux",
    "libxml2.dll": "libxml2",
    "libcrypto-3-arm.dll": "libcrypto",
    "libssl-3-arm.dll": "libssl",
    "libcurl.dll": "libcurl",
    "libEGL.dll": "libEGL",
    "libGLESv2.dll": "libGLESv2",
    "icudt78.dll": "icudt",
    "icuin78.dll": "icuin",
    "icuuc78.dll": "icuuc",
}
ALIASES = {
    "z": ("zlib", "zlib1"),
    "libexpat": ("expat",),
    "libwebp": ("webp",),
    "libwebpdemux": ("webpdemux",),
    "libpng16": ("png16", "png"),
}


def make_import_library(dll_path, library_path, librarian, scratch):
    pe = pefile.PE(str(dll_path))
    if pe.FILE_HEADER.Machine != 0x1C4:
        raise ValueError(f"{dll_path.name} is not an ARMNT binary")

    lines = [f"LIBRARY {dll_path.name}", "EXPORTS"]
    for symbol in pe.DIRECTORY_ENTRY_EXPORT.symbols:
        if symbol.name is None:
            continue
        name = symbol.name.decode("ascii")
        section = pe.get_section_by_rva(symbol.address)
        is_data = not symbol.forwarder and section and not (section.Characteristics & 0x20000000)
        lines.append(f"    {name}{' DATA' if is_data else ''}")
    if len(lines) == 2:
        raise ValueError(f"{dll_path.name} has no named exports")
    definition = scratch / f"{library_path.stem}.def"
    definition.write_text("\n".join(lines) + "\n", encoding="ascii")
    subprocess.run(
        [librarian, "/NOLOGO", "/MACHINE:ARM", f"/DEF:{definition}", f"/OUT:{library_path}"],
        check=True,
    )


def describe_binary(path):
    pe = pefile.PE(str(path))
    imports = []
    if hasattr(pe, "DIRECTORY_ENTRY_IMPORT"):
        imports = [entry.dll.decode("ascii") for entry in pe.DIRECTORY_ENTRY_IMPORT]
    return {
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "machine": f"0x{pe.FILE_HEADER.Machine:04x}",
        "imports": sorted(imports),
    }


def main():
    _, appx, checkout, librarian = sys.argv
    root = Path(checkout)
    host = Path("C:/vcpkg/installed/x64-windows/include")
    target = Path("C:/vcpkg/installed/arm-uwp")
    icu = Path("C:/icu-arm-uwp")
    angle = root / "angle/arm"

    shutil.copytree(host, target / "include", dirs_exist_ok=True)
    shutil.copytree(host / "unicode", icu / "include/unicode", dirs_exist_ok=True)
    cairo_features = target / "include/cairo/cairo-features.h"
    config = cairo_features.read_text(encoding="utf-8")
    config = "\n".join(line for line in config.splitlines() if not (
        line.lstrip().startswith("#define CAIRO_HAS_WIN32_") or
        line.lstrip().startswith("#define CAIRO_HAS_DWRITE_")
    )) + "\n"
    cairo_features.write_text(config, encoding="utf-8")

    with ZipFile(appx) as archive, TemporaryDirectory() as temp:
        scratch = Path(temp)
        provenance = {
            "source_appx": str(appx),
            "source_appx_sha256": hashlib.sha256(Path(appx).read_bytes()).hexdigest(),
            "dlls": {},
        }
        for dll, name in DLLS.items():
            if dll.startswith("icu"):
                binary_dir, library_dir = icu / "bin", icu / "lib"
            elif dll in {"libEGL.dll", "libGLESv2.dll"}:
                binary_dir, library_dir = angle, angle
            else:
                binary_dir, library_dir = target / "bin", target / "lib"
            binary_dir.mkdir(parents=True, exist_ok=True)
            library_dir.mkdir(parents=True, exist_ok=True)
            binary = binary_dir / dll
            binary.write_bytes(archive.read(dll))
            provenance["dlls"][dll] = describe_binary(binary)
            library = library_dir / f"{name}.lib"
            make_import_library(binary, library, librarian, scratch)
            for alias in ALIASES.get(name, ()):
                shutil.copy2(library, library_dir / f"{alias}.lib")
        asset_dir = root / "harness/Assets"
        for filename in ("public_suffix_list.dat", "MPL-2.0-PublicSuffixList.txt"):
            (asset_dir / filename).write_bytes(archive.read(filename))
        for filename in archive.namelist():
            if filename.startswith("Assets/fonts/") and not filename.endswith("/"):
                output = root / "harness/Assets/fonts" / Path(filename).name
                output.parent.mkdir(parents=True, exist_ok=True)
                output.write_bytes(archive.read(filename))
        provenance["nghttp2_present"] = (target / "bin/nghttp2.dll").exists()
        provenance_path = Path(os.environ["RUNNER_TEMP"]) / "apotheosis-network-runtime.json"
        provenance_path.write_text(json.dumps(provenance, indent=2, sort_keys=True) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
