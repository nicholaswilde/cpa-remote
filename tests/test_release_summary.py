"""Unit tests for scripts/release_summary.py."""

from __future__ import annotations

import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "scripts"))

import release_summary  # noqa: E402


def test_format_special_thanks() -> None:
    assert release_summary.format_special_thanks(None) is None
    assert release_summary.format_special_thanks("") is None
    assert (
        release_summary.format_special_thanks("alice", "testing on Cardputer")
        == "Huge thanks to **alice** for testing on Cardputer!"
    )
    assert (
        release_summary.format_special_thanks("alice", "testing!")
        == "Huge thanks to **alice** for testing!"
    )
    assert release_summary.format_special_thanks("*bob*") == "Huge thanks to **bob**!"
    assert (
        release_summary.format_special_thanks("Huge thanks to **carol**!")
        == "Huge thanks to **carol**!"
    )
    assert (
        release_summary.format_special_thanks("### Custom\nBody")
        == "### Custom\nBody"
    )


def test_build_release_notes_groups_and_filters() -> None:
    log = "\n".join(
        [
            "- feat: add macro runner",
            "- feat(ir): support Panasonic protocol",
            "- fix(ble): release media keys explicitly",
            "- refactor(ui): simplify settings rows",
            "- perf: cache wifi snapshot",
            "- style: align footer text",
            "- docs(readme): document IR learning",
            "- chore(release): bump version to v0.1.1",
            "- chore: conductor checkpoint",
            "- random non-conventional commit",
        ]
    )
    notes = release_summary.build_release_notes(
        log,
        "v0.1.0..v0.1.1",
        "v0.1.1",
        thanks="alice",
        thanks_reason="hardware validation",
    )
    assert "### 🚀 **New Features**" in notes
    assert "- Add macro runner" in notes
    assert "- `ir`: Support Panasonic protocol" in notes
    assert "### 🐛 **Bug Fixes**" in notes
    assert "- `ble`: Release media keys explicitly" in notes
    assert "### ✨ **Improvements**" in notes
    assert "- `ui`: Simplify settings rows" in notes
    assert "- Cache wifi snapshot" in notes
    assert "- Align footer text" in notes
    assert "### 📝 **Documentation**" in notes
    assert "- `readme`: Document IR learning" in notes
    assert "bump version" not in notes
    assert "conductor" not in notes
    assert "### 🙏 **Special Thanks**" in notes
    assert "Huge thanks to **alice** for hardware validation!" in notes
    assert (
        "**Full Changelog**: https://github.com/nicholaswilde/cpa-remote/compare/v0.1.0...v0.1.1"
        in notes
    )


def test_build_release_notes_initial_release_url() -> None:
    notes = release_summary.build_release_notes(
        "- feat: initial firmware",
        "HEAD",
        "HEAD",
    )
    assert (
        "**Full Changelog**: https://github.com/nicholaswilde/cpa-remote/commits/HEAD"
        in notes
    )
    assert "Special Thanks" not in notes
