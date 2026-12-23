# Apotheosis Development Status

Last updated: 2026-12-24 (Asia/Shanghai)

## Goal and source of truth

- Execute [`DEVELOPMENT-SPEC.md`](DEVELOPMENT-SPEC.md) against `MoonlightLabCN/Project-Apotheosis`.
- Default development branch for this work: `dev/apotheosis-mobilecore-preview`.
- Final integration target: `media-mf`; do not auto-merge.
- Device validation target: Lumia 950 / 950 XL, Windows 10 Mobile 15254, ARM32.

## Verified starting point

- GitHub CLI authenticated as `Jimmyxiao2009` with `repo` and `workflow` scopes.
- `media-mf` was clean at `6b95283d4ced21a9d2cd32c23e714d3c7faa5646`.
- The experiment branch is a direct descendant of that baseline and its full ARM32 workflow succeeded twice.
- Latest successful experiment full build: [run 46215429430](https://github.com/MoonlightLabCN/Project-Apotheosis/actions/runs/46215429430), commit `ed27a54ba53c68d1bcc7429e6d06440fe576fc6c`.
- Development branch created from `media-mf`; experiment baseline integrated in merge commit `7332b35`.
- Patch-file whitespace policy committed as `c3cec4ec2b43ecbe95dba812b9d4e2048b82c620`; branch pushed.
- Current manifest version after integration: `0.8.0.8`. This is not yet a new preview delivery.

## Task ledger

| ID | Status | Evidence / next action |
|---|---|---|
| P0 audit | In progress | Auth, branches, history, PRs, issues, releases, docs, and successful run inspected. CI hardening audit in progress. |
| P0 branch | Implemented | `dev/apotheosis-mobilecore-preview` exists and tracks the same-named remote branch. |
| P0 CI/CD | In progress | Existing full workflow restored; trigger, cache, signing, verification, and prerelease automation require hardening. |
| P0 docs | In progress | SPEC copied; this status file added. |
| P0 baseline preview | Pending | Must build the exact hardened development SHA, verify signature/package/assets, and publish a prerelease. |
| P1-P6 | Pending | Execute incrementally after P0 baseline delivery. |

## Existing release/version inventory

- Latest stable tag observed: `v0.8.0.6`.
- Existing prerelease backups: `backup-0.8.0.9-20261101`, `ux-backup-0.9.0.0-20261101`.
- Manifest versions in those backup packages still need to be read before selecting the next preview version.

## Blockers and maintainer-only items

- Persistent trusted signing PFX/password are not present in the repository. Until securely configured, previews must be clearly marked test-signed and cannot be claimed as verified in-place upgrades.
- Real-device behavior, GPU/JIT execution, website compatibility, OAuth account interaction, and upgrade installation require maintainer/device validation.

## Delivery log

| Node | Commit | Actions run | Preview | AppX version / signing | Automated checks | Device tests / blockers |
|---|---|---|---|---|---|---|
| P0 baseline | Pending | Pending | Pending | Pending | Pending | Device install and runtime pending |
