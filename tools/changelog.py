#!/usr/bin/env python3
"""Read CHANGELOG.md: what each release changes. The builds turn it into C++ (hal::kReleases, see
src/hal/release_notes.hpp) for the What's new screen, and tools/release.py puts a release's part on GitHub.

Usage:
  python3 tools/changelog.py --out build/generated/release_notes.cpp     (the CMake builds run this)
  python3 tools/changelog.py --need v1.0.2      print that release's notes; an error if there are none
"""
import argparse
import re
import sys
from pathlib import Path

CHANGELOG = Path(__file__).resolve().parent.parent / "CHANGELOG.md"
HEADING = re.compile(r"## (v\d+\.\d+\.\d+)")
NOT_PLAIN = re.compile(r"[^ -~]|[#*`]")  # not in the device's fonts, or markup it would show as it is


def read_changelog(text: str) -> list:
    """[(version, [change, ...]), ...] in the file's order. Stops with the line at fault if something is wrong."""
    releases = []
    for number, line in enumerate(text.splitlines(), 1):
        def stop(why):
            sys.exit(f"CHANGELOG.md:{number}: {why}")
        if line.startswith("## "):
            heading = HEADING.fullmatch(line.rstrip())
            if not heading:
                stop("a release's heading is like: ## v1.0.2")
            if any(version == heading[1] for version, _ in releases):
                stop(f"{heading[1]} is there twice")
            releases.append((heading[1], []))
        elif releases and line.strip():
            changes = releases[-1][1]
            if NOT_PLAIN.search(line):
                stop("plain ASCII text only, without # * or backquotes: the device shows it as it is")
            if line.startswith("- "):
                changes.append(line[2:].strip())
            elif line.startswith("  ") and changes:
                changes[-1] += " " + line.strip()
            else:
                stop("a change starts with '- ', and its next lines are indented")
    for version, changes in releases:
        if not changes:
            sys.exit(f"CHANGELOG.md: {version} has no changes listed")
    return releases


def release_notes(version: str) -> str:
    """The release's changes as GitHub shows them. Stops if the changelog has none."""
    for name, changes in read_changelog(CHANGELOG.read_text(encoding="utf-8")):
        if name == version:
            return "\n".join(f"- {change}" for change in changes)
    sys.exit(f"CHANGELOG.md has no '## {version}' section: say what is new in it first")


def cpp(releases: list) -> str:
    def quoted(text):
        return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'
    lines = ["// Made by tools/changelog.py from CHANGELOG.md: don't edit.", '#include "hal/release_notes.hpp"', "",
             "namespace hal {", "const std::vector<Release> kReleases = {"]
    for version, changes in releases:
        lines.append(f"    {{{quoted(version)}, {{{', '.join(quoted(change) for change in changes)}}}}},")
    return "\n".join(lines + ["};", "} // namespace hal", ""])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", type=Path, help="the C++ file to write")
    ap.add_argument("--need", metavar="VERSION", help="print this release's notes, or fail if there are none")
    args = ap.parse_args()
    if args.need:
        print(release_notes(args.need))
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(cpp(read_changelog(CHANGELOG.read_text(encoding="utf-8"))))


if __name__ == "__main__":
    main()
