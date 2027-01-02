#!/usr/bin/env python3
"""Fetches the scanned surfaces of the test street: plain pictures, each from a fixed address and only as it was when its checksum was written down.

    engine/tools/smooth_street/materials/get.py [FOLDER]     the folder is build/smooth-street/materials if none is given

What they are and where they come from stands in CREDITS.md. Without them the street is painted by program alone.
"""
import hashlib
import pathlib
import sys
import urllib.request

HERE = pathlib.Path(__file__).resolve().parent
MOST = 40_000_000  # bytes in one picture


def main() -> int:
    folder = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parents[3] / "build/smooth-street/materials"
    folder.mkdir(parents=True, exist_ok=True)
    for line in (HERE / "list.txt").read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        name, checksum, address = line.split()
        to = folder / name
        if to.exists() and hashlib.sha256(to.read_bytes()).hexdigest() == checksum:
            continue
        asked = urllib.request.Request(address, headers={"User-Agent": "picture-fetcher/1.0"})
        with urllib.request.urlopen(asked, timeout=60) as answer:
            data = answer.read(MOST)
        if hashlib.sha256(data).hexdigest() != checksum or not data.startswith(b"\xff\xd8\xff"):
            print(f"{name}: this is not the picture it was; left out", file=sys.stderr)
            return 1
        to.write_bytes(data)
        print(name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
