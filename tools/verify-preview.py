#!/usr/bin/env python3
"""Verify a downloaded Apotheosis ARM32 preview directory."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
import zipfile
import xml.etree.ElementTree as ET


class VerificationError(RuntimeError):
    pass


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def verify_checksums(directory: Path) -> None:
    checksum_file = directory / "SHA256SUMS.txt"
    if not checksum_file.is_file():
        raise VerificationError("SHA256SUMS.txt is missing")
    for raw_line in checksum_file.read_text(encoding="utf-8").splitlines():
        if not raw_line.strip():
            continue
        try:
            expected, name = raw_line.split("  ", 1)
        except ValueError as exc:
            raise VerificationError(f"invalid checksum line: {raw_line!r}") from exc
        candidate = directory / name
        if candidate.resolve().parent != directory.resolve():
            raise VerificationError(f"checksum path escapes preview directory: {name}")
        if not candidate.is_file():
            raise VerificationError(f"checksum target is missing: {name}")
        if sha256(candidate) != expected:
            raise VerificationError(f"checksum mismatch: {name}")


def verify_no_private_material(directory: Path) -> None:
    for path in directory.rglob("*"):
        if not path.is_file():
            continue
        lowered = path.name.lower()
        if lowered.endswith((".pfx", ".p12", ".key")) or (
            lowered.endswith(".pem") and ("private" in lowered or "key" in lowered)
        ):
            raise VerificationError(f"private signing material is not allowed: {path.name}")
        if "password" in lowered or "secret" in lowered:
            raise VerificationError(f"secret-like file is not allowed: {path.name}")


def verify_appx(path: Path, version: str, publisher: str) -> None:
    if not path.is_file():
        raise VerificationError(f"AppX is missing: {path.name}")
    try:
        with zipfile.ZipFile(path) as archive:
            manifest = ET.fromstring(archive.read("AppxManifest.xml"))
    except (KeyError, zipfile.BadZipFile, ET.ParseError) as exc:
        raise VerificationError(f"invalid AppX manifest: {path.name}") from exc
    identity = next((node for node in manifest if node.tag.endswith("Identity")), None)
    if identity is None:
        raise VerificationError("AppX Identity is missing")
    attributes = identity.attrib
    if attributes.get("Version") != version:
        raise VerificationError(f"AppX version mismatch: {attributes.get('Version')}")
    if attributes.get("ProcessorArchitecture", "").lower() != "arm":
        raise VerificationError("AppX is not ARM")
    if attributes.get("Publisher") != publisher:
        raise VerificationError(f"AppX publisher mismatch: {attributes.get('Publisher')}")


def verify_certificate(directory: Path, version: str) -> None:
    certificate = directory / f"Harness_{version}_ARM.cer"
    recorded = directory / "certificate-sha256.txt"
    if not certificate.is_file() or not recorded.is_file():
        raise VerificationError("certificate or certificate hash is missing")
    expected = recorded.read_text(encoding="utf-8").strip().split()[0].lower()
    if sha256(certificate) != expected:
        raise VerificationError("certificate hash mismatch")


def verify_metadata(directory: Path, version: str, commit: str) -> None:
    metadata_file = directory / "build-metadata.json"
    if not metadata_file.is_file():
        raise VerificationError("build-metadata.json is missing")
    metadata = json.loads(metadata_file.read_text(encoding="utf-8"))
    if metadata.get("version") != version:
        raise VerificationError("metadata version mismatch")
    if metadata.get("commit") != commit:
        raise VerificationError("metadata commit mismatch")
    signing_file = directory / "signing-type.txt"
    if not signing_file.is_file():
        raise VerificationError("signing-type.txt is missing")
    signing = signing_file.read_text(encoding="utf-8").strip()
    if signing not in {"test", "test-signed", "persistent"}:
        raise VerificationError(f"unknown signing type: {signing}")


def verify_preview(directory: Path, version: str, commit: str, publisher: str) -> None:
    if not re.fullmatch(r"\d+\.\d+\.\d+\.\d+", version):
        raise VerificationError("version must be a four-part numeric AppX version")
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise VerificationError("commit must be a full lowercase SHA-1")
    if not directory.is_dir():
        raise VerificationError("preview directory does not exist")
    verify_no_private_material(directory)
    verify_checksums(directory)
    verify_appx(directory / f"Harness_{version}_ARM.appx", version, publisher)
    verify_certificate(directory, version)
    verify_metadata(directory, version, commit)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dir", required=True, type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--publisher", default="CN=EdgeHTMLReborn")
    args = parser.parse_args(argv)
    try:
        verify_preview(args.dir, args.version, args.commit, args.publisher)
    except (VerificationError, OSError, json.JSONDecodeError) as exc:
        print(f"preview verification failed: {exc}", file=sys.stderr)
        return 1
    print(f"preview verification passed: {args.version} {args.commit}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
