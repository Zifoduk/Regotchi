# What's new

What each release changes, newest first, for the person using the device. After an update the device shows every
release since the one it had (the What's new screen), and GitHub's release page shows the release's own. So:

- Add a `## vX.Y.Z` section before tagging a release: one can't be built without it.
- One `- ` line per change, short and friendly, with no full stop at the end. A line may wrap, indented.
- Plain text only: no `*`, backquotes or `#`, and only ASCII, which is what the device's fonts have.

`tools/changelog.py` reads this file and builds it into the firmware.

## v1.3.0

- A new cat starts with a short tutorial: six cards on the basics, which you can skip
- The new Guide explains how everything works, one topic at a time. It is at the top of Settings
- The first time you open a page, a tip points out something handy. To see the tips on a game you already have, tap
  Play the tutorial again at the end of the Guide

## v1.2.0

- Set a new task's time on a clock face, like on Android: tap or drag to the hour, then the minute

## v1.1.0

- Say a new task out loud, or type it on the new keyboard
- After an update, this screen shows what changed
- If the device ever freezes, it restarts by itself after about a minute

## v1.0.1

- Updates can now be built and signed by GitHub. The game is unchanged

## v1.0.0

- The first release: the game so far, with updates over Wi-Fi
