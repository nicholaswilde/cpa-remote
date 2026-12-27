#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = []
# ///
"""Generate categorized GitHub release notes from git commit history."""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

REPO_URL = "https://github.com/nicholaswilde/cpa-remote"
CONVENTIONAL_RE = re.compile(r"^- (\w+)(\([^)]+\))?!?:\s*(.*)")


def run_cmd(args: list[str]) -> str:
    return subprocess.check_output(args, text=True).strip()


def format_special_thanks(thanks: str | None, reason: str | None = None) -> str | None:
    if not thanks:
        return None
    thanks = thanks.strip()
    if thanks.startswith("###"):
        return thanks
    if thanks.startswith("Huge thanks") or "\n" in thanks:
        return thanks
    name = thanks.strip("*")
    if reason:
        reason = reason.strip()
        if not reason.endswith("!"):
            reason += "!"
        return f"Huge thanks to **{name}** for {reason}"
    return f"Huge thanks to **{name}**!"


def resolve_range(range_arg: str | None) -> tuple[str, str]:
    tags = [t for t in run_cmd(["git", "tag", "--sort=-v:refname"]).splitlines() if t]
    if range_arg:
        parts = range_arg.split("..")
        if len(parts) == 2:
            return range_arg, parts[1]
        latest = parts[0]
        if latest in tags:
            idx = tags.index(latest)
            if idx + 1 < len(tags):
                return f"{tags[idx + 1]}..{latest}", latest
            return latest, latest
        return range_arg, (tags[0] if tags else latest)

    if len(tags) < 2:
        latest = tags[0] if tags else "HEAD"
        return latest, latest
    return f"{tags[1]}..{tags[0]}", tags[0]


def build_release_notes(
    log_output: str,
    git_range: str,
    latest: str,
    thanks: str | None = None,
    thanks_reason: str | None = None,
) -> str:
    sections: dict[str, list[str]] = {
        "feat": [],
        "fix": [],
        "improve": [],
        "docs": [],
    }

    for line in log_output.splitlines():
        lower = line.lower()
        if "conductor" in lower or "checkpoint" in lower:
            continue

        match = CONVENTIONAL_RE.match(line.strip())
        if not match:
            continue

        type_str, scope, msg = match.groups()
        scope_name = scope[1:-1] if scope else None
        if type_str == "chore" and scope_name == "release":
            continue

        msg = msg.strip()
        if msg:
            msg = msg[0].upper() + msg[1:]
        entry = f"- `{scope_name}`: {msg}" if scope_name else f"- {msg}"

        if type_str == "feat":
            sections["feat"].append(entry)
        elif type_str == "fix":
            sections["fix"].append(entry)
        elif type_str in {"refactor", "perf", "style"}:
            sections["improve"].append(entry)
        elif type_str == "docs":
            sections["docs"].append(entry)

    summary: list[str] = []
    if sections["feat"]:
        summary.append("### 🚀 **New Features**\n\n" + "\n".join(sections["feat"]) + "\n")
    if sections["fix"]:
        summary.append("### 🐛 **Bug Fixes**\n\n" + "\n".join(sections["fix"]) + "\n")
    if sections["improve"]:
        summary.append("### ✨ **Improvements**\n\n" + "\n".join(sections["improve"]) + "\n")
    if sections["docs"]:
        summary.append("### 📝 **Documentation**\n\n" + "\n".join(sections["docs"]) + "\n")

    thanks_entry = format_special_thanks(thanks, thanks_reason)
    if thanks_entry:
        summary.append(f"### 🙏 **Special Thanks**\n\n{thanks_entry}\n")

    if ".." in git_range:
        url_range = git_range.replace("..", "...")
        summary.append(f"**Full Changelog**: {REPO_URL}/compare/{url_range}\n")
    else:
        summary.append(f"**Full Changelog**: {REPO_URL}/commits/{latest}\n")

    return "\n".join(summary)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate GitHub release summary")
    parser.add_argument(
        "range",
        nargs="?",
        default=None,
        help="Git commit or tag range (e.g. v0.1.0..v0.1.1)",
    )
    parser.add_argument(
        "--thanks",
        "--special-thanks",
        dest="thanks",
        default=None,
        help="Person to thank or full thanks message",
    )
    parser.add_argument(
        "--for",
        "--reason",
        dest="thanks_reason",
        default=None,
        help="Reason or contribution to thank the person for",
    )
    parser.add_argument(
        "--draft",
        action="store_true",
        help="Explicitly keep/set the release as draft when editing",
    )
    parser.add_argument(
        "--prerelease",
        action="store_true",
        help="Explicitly mark the release as prerelease when editing",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Print summary without updating GitHub release",
    )
    args = parser.parse_args()

    git_range, latest = resolve_range(args.range)
    print(f"Using range: {git_range}")

    log_output = run_cmd(["git", "log", "--pretty=format:- %s", git_range])
    notes = build_release_notes(log_output, git_range, latest, args.thanks, args.thanks_reason)

    if args.dry_run:
        print("Dry run summary output:\n")
        print(notes)
        return 0

    tmp_path = ""
    try:
        with tempfile.NamedTemporaryFile(
            mode="w", encoding="utf-8", suffix=".md", delete=False
        ) as fh:
            fh.write(notes)
            tmp_path = fh.name

        cmd = ["gh", "release", "edit", latest]
        if args.draft:
            cmd.append("--draft")
        if args.prerelease:
            cmd.append("--prerelease")
        cmd.extend(["-F", tmp_path])

        print(f"Updating release for {latest}...")
        url = run_cmd(cmd)
        print(f"Release updated: {url}")
    except subprocess.CalledProcessError as exc:
        print(f"Failed to update release: {exc}", file=sys.stderr)
        return 1
    finally:
        if tmp_path and os.path.exists(tmp_path):
            os.remove(tmp_path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
