#!/usr/bin/env python3
"""Serve an update package over HTTP, so the device can download it over Wi-Fi: the server half of OTA.

It serves the files of an UPDATE folder (MANIFEST.TXT, FIRMWARE.BIN, ASSETS.PAK, made by tools/make_update.py) and
answers requests for part of a file (Range), so a download that broke goes on where it stopped. The device fetches
the manifest first, then each file into its memory card's UPDATE/ folder, checks them, and offers the update
(src/hal/update_download.hpp). Start a download from the board's console with the address this prints:

  update get http://192.168.0.26:8765/

Usage:
  python3 tools/serve_update.py [build/card/UPDATE] [--port 8765]
  tools/esp32.sh serve        (the same, for build/card/UPDATE)
"""
import argparse
import http.server
import re
import socket
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FILES = ("MANIFEST.TXT", "FIRMWARE.BIN", "ASSETS.PAK")  # all it serves: nothing else in the folder is reachable
PIECE = 64 * 1024


def lan_address() -> str:
    """This computer's address on the local network (a UDP socket 'connected' to a private address sends nothing)."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.connect(("10.255.255.255", 1))
            return probe.getsockname()[0]
        except OSError:
            return "127.0.0.1"


def handler_for(folder: Path):
    class UpdateHandler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            name = self.path.lstrip("/")
            path = folder / name
            if name not in FILES or not path.is_file():
                self.send_error(404)
                return
            size = path.stat().st_size
            start = 0
            wanted = re.fullmatch(r"bytes=(\d+)-", self.headers.get("Range", ""))
            if wanted:
                start = int(wanted.group(1))
                if start >= size:
                    self.send_response(416)
                    self.send_header("Content-Range", f"bytes */{size}")
                    self.end_headers()
                    return
                self.send_response(206)
                self.send_header("Content-Range", f"bytes {start}-{size - 1}/{size}")
            else:
                self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(size - start))
            self.send_header("Accept-Ranges", "bytes")
            self.end_headers()
            with path.open("rb") as f:
                f.seek(start)
                try:
                    for piece in iter(lambda: f.read(PIECE), b""):
                        self.wfile.write(piece)
                except (BrokenPipeError, ConnectionResetError):
                    self.log_message("%s: the device stopped after part of it", name)

        def log_message(self, format, *args):
            sys.stderr.write(f"[serve] {self.address_string()} {format % args}\n")

    return UpdateHandler


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("folder", type=Path, nargs="?", default=ROOT / "build/card/UPDATE", help="the UPDATE folder")
    ap.add_argument("--port", type=int, default=8765)
    args = ap.parse_args()
    manifest = args.folder / "MANIFEST.TXT"
    if not manifest.is_file():
        sys.exit(f"{manifest} isn't there: make the package first (tools/esp32.sh package)")

    server = http.server.ThreadingHTTPServer(("", args.port), handler_for(args.folder))
    print(f"Serving {args.folder} ({manifest.read_text().splitlines()[0]})", flush=True)
    print(f"On the board's console:  update get http://{lan_address()}:{args.port}/", flush=True)
    print("Ctrl+C stops it.", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
