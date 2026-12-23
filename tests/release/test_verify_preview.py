import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import zipfile


ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("verify_preview", ROOT / "tools/verify-preview.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)

VERSION = "0.9.0.1"
COMMIT = "a" * 40
PUBLISHER = "CN=EdgeHTMLReborn"


class PreviewVerificationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.directory = Path(self.temp.name)
        self.write_fixture()

    def tearDown(self):
        self.temp.cleanup()

    def write_fixture(self, architecture="arm", signing="test"):
        manifest = (
            '<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10">'
            f'<Identity Version="{VERSION}" Publisher="{PUBLISHER}" '
            f'ProcessorArchitecture="{architecture}" /></Package>'
        )
        with zipfile.ZipFile(self.directory / f"Harness_{VERSION}_ARM.appx", "w") as archive:
            archive.writestr("AppxManifest.xml", manifest)
        (self.directory / f"Harness_{VERSION}_ARM.cer").write_bytes(b"synthetic certificate")
        (self.directory / "certificate-sha256.txt").write_text(
            hashlib.sha256(b"synthetic certificate").hexdigest() + "\n"
        )
        (self.directory / "build-metadata.json").write_text(
            json.dumps({"version": VERSION, "commit": COMMIT})
        )
        (self.directory / "signing-type.txt").write_text(signing + "\n")
        (self.directory / "INSTALL.txt").write_text("synthetic install notes\n")
        (self.directory / "cacert.pem").write_text("synthetic public CA bundle\n")
        self.write_checksums()

    def write_checksums(self):
        lines = []
        for path in sorted(self.directory.iterdir()):
            if path.name == "SHA256SUMS.txt" or not path.is_file():
                continue
            lines.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}")
        (self.directory / "SHA256SUMS.txt").write_text("\n".join(lines) + "\n")

    def verify(self):
        MODULE.verify_preview(self.directory, VERSION, COMMIT, PUBLISHER)

    def test_valid_preview(self):
        self.verify()

    def test_pipeline_test_signed_label(self):
        self.write_fixture(signing="test-signed")
        self.verify()

    def test_persistent_signing_label(self):
        self.write_fixture(signing="persistent")
        self.verify()

    def test_checksum_mismatch(self):
        (self.directory / "INSTALL.txt").write_text("tampered")
        with self.assertRaises(MODULE.VerificationError):
            self.verify()

    def test_wrong_architecture(self):
        self.write_fixture(architecture="x64")
        with self.assertRaises(MODULE.VerificationError):
            self.verify()

    def test_private_material_rejected(self):
        (self.directory / "private.pfx").write_bytes(b"not allowed")
        with self.assertRaises(MODULE.VerificationError):
            self.verify()


if __name__ == "__main__":
    unittest.main()
