# Preview Verification

Use the standalone verifier after downloading an Apotheosis ARM32 prerelease. It checks the downloaded bytes independently of the publishing workflow.

## Command

```bash
gh release download <preview-tag> --repo MoonlightLabCN/Project-Apotheosis --dir preview
python3 tools/verify-preview.py \
  --dir preview \
  --version <four-part-version> \
  --commit <full-commit-sha>
```

The publisher defaults to `CN=EdgeHTMLReborn`. Override it only when verifying a deliberately different package identity.

## Checks

- Every file listed in `SHA256SUMS.txt` exists and matches its hash.
- No PFX/P12/private-key or secret-like files are present; the public `cacert.pem` bundle is allowed.
- `AppxManifest.xml` contains the expected version, publisher, and ARM architecture.
- The public certificate matches `certificate-sha256.txt`.
- `build-metadata.json` matches the expected version and commit.
- `signing-type.txt` is `test` or `persistent`.

## Boundary

A passing result proves package identity and downloaded-byte integrity. It does not prove trusted signing, in-place upgrade compatibility, Lumia runtime behavior, GPU/JIT execution, website compatibility, media, IME, OAuth, or background behavior. Those remain device-maintainer tests.
