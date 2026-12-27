---
name: release
description: Automates versioning, validation, tagging, and atomic push for cpa-remote using scripts/release.sh.
---
# /release

Automates versioning, validation, tagging, and deployment for `cpa-remote`.

## Description

Executes `scripts/release.sh` (or `task release`). It checks branch/cleanliness on `main`, fetches tags, computes the next semver (or uses an explicit version), runs `task check`, `task test`, and `task merge`, updates `version.txt` (without leading `v`) when changed, commits `chore(release): bump version to vX.Y.Z`, tags `vX.Y.Z`, and pushes atomically to trigger `.github/workflows/release.yaml`.

## Protocol

1. Optional dry run to inspect the target version:
   ```bash
   ./scripts/release.sh --dry-run [patch|minor|major|vX.Y.Z]
   ```
2. Run the release:
   ```bash
   ./scripts/release.sh [patch|minor|major|vX.Y.Z]
   # or
   task release -- [patch|minor|major|vX.Y.Z]
   ```
3. Wait for `.github/workflows/release.yaml` to create the draft GitHub release with:
   - `cpa-remote-<tag>-m5stack-stamps3.zip`
   - `cpa-remote-<tag>-merged.bin`
   - `cpa-remote-<tag>-firmware.bin`
   - `SHA256SUMS.txt`
4. Run `/release-summary` to polish the draft release notes before publishing.
