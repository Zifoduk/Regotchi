#!/usr/bin/env python3
"""Publish an update package as a GitHub release, which devices download by themselves: the host half of OTA.

tools/esp32.sh release VERSION runs this twice: "check" before the build (nothing is built that couldn't be
published), and "publish" after it, with the signed package in build/release/UPDATE. The package is signed on this
computer (tools/make_update.py); the private key never goes to GitHub.

GitHub always serves the files of the newest release at one address, which is what a device's update server is set to
(once, on the board's console):

  update server https://github.com/OWNER/REPO/releases/latest/download/

The repository is the one this clone was pushed to, and must be public: devices download without logging in.
Needs GitHub's command line tool, logged in (https://cli.github.com, then: gh auth login).

Usage:
  tools/esp32.sh release v1.0.0 --notes "What is new"
  tools/esp32.sh release v1.0.0 --dry-run     (build and sign only; needs neither GitHub nor a clean tree)
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PACKAGE = ROOT / "build/release/UPDATE"
FILES = ("MANIFEST.TXT", "FIRMWARE.BIN", "ASSETS.PAK")
VERSION = r"v\d+\.\d+\.\d+"
ONLINE_TRIES = 6  # GitHub can take a few seconds to serve a new release as the latest
ONLINE_WAIT_S = 5


def run(*command) -> str:
    """The command's output. Stops with what it said if it fails."""
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"{' '.join(command[:3])} failed: {result.stderr.strip()}")
    return result.stdout.strip()


def check_can_publish(version: str) -> str:
    """Stops unless this commit can be released as version. Returns the repository, OWNER/REPO."""
    if not shutil.which("gh"):
        sys.exit("GitHub's command line tool isn't installed: see https://cli.github.com, then run: gh auth login")
    if run("git", "status", "--porcelain"):
        sys.exit("there are uncommitted changes: a release must be a commit anyone can build")
    if not run("git", "remote"):
        sys.exit("this repository isn't on GitHub yet: it has no remote")
    repo = json.loads(run("gh", "repo", "view", "--json", "nameWithOwner,visibility"))
    name = repo["nameWithOwner"]
    if repo["visibility"] != "PUBLIC":
        sys.exit(f"{name} isn't public: devices download without logging in, so they couldn't reach its releases")
    commit = run("git", "rev-parse", "HEAD")
    runs = json.loads(run("gh", "run", "list", "--repo", name, "--workflow", "ci.yml", "--commit", commit,
                          "--json", "status,conclusion"))
    if not runs:
        sys.exit(f"CI hasn't run on {commit[:7]}: push it first")
    if runs[0]["conclusion"] != "success":  # the newest run
        sys.exit(f"CI hasn't passed on {commit[:7]} ({runs[0]['conclusion'] or runs[0]['status']})")
    releases = json.loads(run("gh", "release", "list", "--repo", name, "--limit", "1000", "--json", "tagName"))
    if any(release["tagName"] == version for release in releases):
        sys.exit(f"{version} is released already")
    return name


def check_package(version: str):
    """Stops unless the package just built is whole and is this version."""
    missing = [name for name in FILES if not (PACKAGE / name).is_file()]
    if missing:
        sys.exit(f"{PACKAGE} has no {', '.join(missing)}")
    built = (PACKAGE / "MANIFEST.TXT").read_text().splitlines()[0]
    if built != f"version {version}":
        sys.exit(f"the package says '{built}', not {version}")


def online_problem(folder: str) -> str:
    """What stops a device from downloading the package from folder, "" if nothing does. Asks as a device would: not
    logged in, and for part of a file, which a broken download needs to go on."""
    try:
        with urllib.request.urlopen(folder + "MANIFEST.TXT", timeout=30) as reply:
            if reply.read() != (PACKAGE / "MANIFEST.TXT").read_bytes():
                return "it still serves another release"
        for name in FILES[1:]:
            request = urllib.request.Request(folder + name, headers={"Range": "bytes=1-1"})
            with urllib.request.urlopen(request, timeout=30) as reply:
                size = (PACKAGE / name).stat().st_size
                if reply.status != 206 or reply.headers.get("Content-Range") != f"bytes 1-1/{size}":
                    return f"{name} isn't served as it should be (status {reply.status})"
    except (urllib.error.URLError, TimeoutError) as error:
        return str(error)
    return ""


def publish(version: str, notes: str):
    repo = check_can_publish(version)  # again: the build takes minutes
    # With files given, gh uploads them to a draft and publishes it last, so devices never see half a release.
    print(run("gh", "release", "create", version, *(str(PACKAGE / name) for name in FILES), "--repo", repo,
              "--target", run("git", "rev-parse", "HEAD"), "--title", version, "--notes", notes, "--latest"))
    folder = f"https://github.com/{repo}/releases/latest/download/"
    for attempt in range(ONLINE_TRIES):
        problem = online_problem(folder)
        if not problem:
            break
        if attempt < ONLINE_TRIES - 1:
            time.sleep(ONLINE_WAIT_S)
    if problem:
        sys.exit(f"{version} is published, but {folder} doesn't work for devices: {problem}")
    print(f"{version} is live. Devices that check GitHub get it within a day, or with Settings > Updates > Check now.")
    print(f"To make a device check GitHub (once, on its console):  update server {folder}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("step", choices=("check", "publish"))
    ap.add_argument("version", help="the release's name and the firmware's version, e.g. v1.0.0")
    ap.add_argument("--notes", default="", help="what is new, shown on the release's page")
    ap.add_argument("--dry-run", action="store_true", help="build and sign the package, but publish nothing")
    args = ap.parse_args()
    if not re.fullmatch(VERSION, args.version):
        ap.error(f"{args.version!r} isn't a version like v1.0.0")
    if args.step == "check":
        if not args.dry_run:
            check_can_publish(args.version)
        return
    check_package(args.version)
    if args.dry_run:
        print(f"Dry run: {PACKAGE} is ready, and nothing was published.")
    else:
        publish(args.version, args.notes)


if __name__ == "__main__":
    main()
