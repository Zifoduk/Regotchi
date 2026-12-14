#!/usr/bin/env python3
"""Hot reload for the simulator: rebuild and relaunch it whenever a source file changes.

    python3 tools/sim_watch.py [simulator args...]      e.g.  --fresh --zoom 2

On every save under src/, platform/, config/, assets/sprites/, tools/png2c.py or CMakeLists.txt:
  - the simulator is rebuilt while the old one keeps running;
  - if the build fails, the errors are printed and the old one stays up;
  - if it succeeds, the old one is closed (it saves on the way out) and the new one starts
    with the same game, clock, speed and window position.

Closing the window (Esc) stops the watcher. If the simulator crashes, the watcher waits for the
next change. Ctrl+C stops both.
"""
import ctypes
import os
import signal
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
SIM = os.path.join(BUILD, "tamagotchi_sim")
SESSION = os.path.join(BUILD, "sim_session.txt")

WATCH_DIRS = ["src", "platform", "config", "assets/sprites"]
WATCH_FILES = ["CMakeLists.txt", "tools/png2c.py"]
WATCH_EXT = {".c", ".cpp", ".h", ".hpp", ".png", ".txt", ".py"}
POLL_S = 0.3
SETTLE_S = 0.3  # editors write files in bursts: wait for quiet before building


def log(msg):
    print(f"\033[36m[watch]\033[0m {msg}", flush=True)


def snapshot():
    stamps = {}
    paths = [os.path.join(ROOT, f) for f in WATCH_FILES]
    for d in WATCH_DIRS:
        for dirpath, _, files in os.walk(os.path.join(ROOT, d)):
            paths += [os.path.join(dirpath, f) for f in files if os.path.splitext(f)[1] in WATCH_EXT]
    for p in paths:
        try:
            stamps[p] = os.stat(p).st_mtime_ns
        except FileNotFoundError:
            pass
    return stamps


def changed(old, new):
    return sorted(os.path.relpath(p, ROOT) for p in old.keys() | new.keys() if old.get(p) != new.get(p))


def build(configure):
    if configure:
        cmd = ["cmake", "-S", ROOT, "-B", BUILD, "-DCMAKE_BUILD_TYPE=Debug"]
        if subprocess.run(cmd, cwd=ROOT).returncode != 0:
            return False
    started = time.monotonic()
    ok = subprocess.run(["cmake", "--build", BUILD, "-j", "--target", "tamagotchi_sim"], cwd=ROOT).returncode == 0
    log(f"build {'ok' if ok else 'FAILED'} in {time.monotonic() - started:.1f}s")
    return ok


def die_with_parent():
    # Linux: if the watcher is killed outright (e.g. Stop in VS Code), the simulator still gets a
    # SIGTERM, so it saves and closes instead of being left behind.
    try:
        ctypes.CDLL(None, use_errno=True).prctl(1, signal.SIGTERM)  # PR_SET_PDEATHSIG
    except (OSError, AttributeError):
        pass


def launch(args):
    log("starting simulator " + " ".join(args))
    return subprocess.Popen([SIM, *args, "--session", SESSION], cwd=ROOT, preexec_fn=die_with_parent)


def stop(proc):
    if proc is None or proc.poll() is not None:
        return
    proc.send_signal(signal.SIGTERM)  # SDL turns this into a normal quit, so the game is saved
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()


def main():
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))  # stop the simulator cleanly on the way out
    args = sys.argv[1:]
    try:
        os.remove(SESSION)  # each watch session starts from the real clock (or --start)
    except FileNotFoundError:
        pass

    stamps = snapshot()
    proc = launch(args) if build(configure=True) else None
    args = [a for a in args if a != "--fresh"]  # only wipe the save on the first launch

    try:
        while True:
            time.sleep(POLL_S)
            if proc is not None and proc.poll() is not None:
                if proc.returncode == 0:
                    log("simulator closed, stopping")
                    return
                log(f"simulator exited with code {proc.returncode}; waiting for a change")
                proc = None

            new = snapshot()
            if new == stamps:
                continue
            while True:  # let a burst of saves finish
                time.sleep(SETTLE_S)
                settled = snapshot()
                if settled == new:
                    break
                new = settled
            files = changed(stamps, new)
            stamps = new
            log("changed: " + ", ".join(files[:5]) + (" ..." if len(files) > 5 else ""))

            if build(configure=False):
                stop(proc)
                proc = launch(args)
            elif proc is not None:
                log("keeping the running simulator")
    except (KeyboardInterrupt, SystemExit):
        pass
    finally:
        stop(proc)


if __name__ == "__main__":
    main()
