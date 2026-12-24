#!/usr/bin/env python3
"""Publish an update package as a GitHub release, which devices download by themselves: the host half of OTA.

Two ways to release, both ending here:
  - Push a tag (git tag v1.0.2 && git push origin v1.0.2): GitHub Actions tests, builds and, once you approve it,
    signs with its own key and publishes (.github/workflows/release.yml).
  - tools/esp32.sh release VERSION: the same on this computer, signed with the master key. It runs this twice: "check"
    before the build (nothing is built that couldn't be published), and "publish" after it, with the signed package
    in build/release/UPDATE.

GitHub always serves the files of the newest release at one address, which is what a device's update server is set to
(once, on the board's console):

  update server https://github.com/OWNER/REPO/releases/latest/download/

The repository is the one this clone was pushed to, and must be public: devices download without logging in.
Needs GitHub's command line tool, logged in (https://cli.github.com, then: gh auth login).

Usage:
  tools/esp32.sh release v1.0.0               (its notes are its part of CHANGELOG.md, as the device shows them)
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

sys.path.insert(0, str(Path(__file__).resolve().parent))  # changelog sits next to this file
from changelog import release_notes  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
PACKAGE = ROOT / "build/release/UPDATE"
FILES = ("MANIFEST.TXT", "FIRMWARE.BIN", "ASSETS.PAK")
KEYS_HEADER = ROOT / "src/hal/update_keys.hpp"
TRUSTED_KEYS = ("kUpdateKey", "kReleaseKey")
VERSION = r"v\d+\.\d+\.\d+"
ONLINE_TRIES = 6  # GitHub can take a few seconds to serve a new release as the latest
ONLINE_WAIT_S = 5


def run(*command) -> str:
    """The command's output. Stops with what it said if it fails."""
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"{' '.join(command[:3])} failed: {result.stderr.strip()}")
    return result.stdout.strip()


def check_can_publish(version: str, tested: bool) -> str:
    """Stops unless this commit can be released as version. Returns the repository, OWNER/REPO. tested: CI is known to
    have passed (the release workflow runs it first)."""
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
    if not tested:
        check_ci(name)
    releases = json.loads(run("gh", "release", "list", "--repo", name, "--limit", "1000", "--json", "tagName"))
    if any(release["tagName"] == version for release in releases):
        sys.exit(f"{version} is released already")
    return name


def check_ci(name: str):
    """Stops unless CI has passed on this commit."""
    commit = run("git", "rev-parse", "HEAD")
    runs = json.loads(run("gh", "run", "list", "--repo", name, "--workflow", "ci.yml", "--commit", commit,
                          "--json", "status,conclusion"))
    if not runs:
        sys.exit(f"CI hasn't run on {commit[:7]}: push it first")
    if runs[0]["conclusion"] != "success":  # the newest run
        sys.exit(f"CI hasn't passed on {commit[:7]} ({runs[0]['conclusion'] or runs[0]['status']})")


def check_package(version: str):
    """Stops unless the package just built is whole, is this version, and is signed with a key devices trust."""
    missing = [name for name in FILES if not (PACKAGE / name).is_file()]
    if missing:
        sys.exit(f"{PACKAGE} has no {', '.join(missing)}")
    built = (PACKAGE / "MANIFEST.TXT").read_text().splitlines()[0]
    if built != f"version {version}":
        sys.exit(f"the package says '{built}', not {version}")
    if not signed_by_trusted_key((PACKAGE / "MANIFEST.TXT").read_bytes()):
        sys.exit(f"the package isn't signed with a key in {KEYS_HEADER.relative_to(ROOT)}: devices would refuse it")


def signed_by_trusted_key(manifest: bytes) -> bool:
    """As UpdateManifest::signed_ok() in src/hal/update_package.hpp, with the keys the board's firmware has."""
    from cryptography.exceptions import InvalidSignature
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
    signed, _, signature = manifest.partition(b"signature ")
    header = KEYS_HEADER.read_text()
    for name in TRUSTED_KEYS:
        numbers = re.search(rf"{name}\[32\] = \{{([^}}]*)\}}", header).group(1)
        key = Ed25519PublicKey.from_public_bytes(bytes(int(number, 16) for number in numbers.split(",")))
        try:
            key.verify(bytes.fromhex(signature.decode()), signed)
            return True
        except InvalidSignature:
            pass
    return False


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


def publish(version: str, tested: bool):
    repo = check_can_publish(version, tested)  # again: the build takes minutes
    # With files given, gh uploads them to a draft and publishes it last, so devices never see half a release.
    print(run("gh", "release", "create", version, *(str(PACKAGE / name) for name in FILES), "--repo", repo,
              "--target", run("git", "rev-parse", "HEAD"), "--title", version, "--latest",
              "--notes", release_notes(version)))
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
    ap.add_argument("--tested", action="store_true", help="CI has passed on this commit: don't ask GitHub")
    ap.add_argument("--dry-run", action="store_true", help="build and sign the package, but publish nothing")
    args = ap.parse_args()
    if not re.fullmatch(VERSION, args.version):
        ap.error(f"{args.version!r} isn't a version like v1.0.0")
    release_notes(args.version)  # stops if CHANGELOG.md doesn't say what is new in it
    if args.step == "check":
        if not args.dry_run:
            check_can_publish(args.version, args.tested)
        return
    check_package(args.version)
    if args.dry_run:
        print(f"Dry run: {PACKAGE} is ready, and nothing was published.")
    else:
        publish(args.version, args.tested)


if __name__ == "__main__":
    main()
