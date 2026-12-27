---
name: release-summary
description: Generates categorized GitHub release notes from git logs using scripts/release_summary.py.
---
# /release-summary [range]

Generates clean, categorized GitHub release notes from Conventional Commits.

## Description

Uses `scripts/release_summary.py` (or `task release:summary`) to group commits into New Features, Bug Fixes, Improvements, and Documentation, then updates the target GitHub release in-place via `gh release edit`.

## Protocol

1. Preview release notes without touching GitHub:
   ```bash
   uv run scripts/release_summary.py [range] --dry-run
   ```
2. Update the GitHub release (if no range is provided, detects the latest two tags):
   ```bash
   uv run scripts/release_summary.py [range]
   # or
   task release:summary -- [range]
   ```
3. **Special Thanks**: Pass `--thanks` (and optionally `--for` / `--reason`):
   ```bash
   uv run scripts/release_summary.py [range] --thanks "<Name>" --for "<reason>"
   uv run scripts/release_summary.py [range] --thanks "Huge thanks to **<Name>** for <reason>!"
   ```
4. Pass `--draft` or `--prerelease` only when intentionally setting those flags (omitting them preserves an existing release's publish state).
