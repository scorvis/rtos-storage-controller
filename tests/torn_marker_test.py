#!/usr/bin/env python3

import os
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

BLOCK_SIZE = 512
MARKER_A = 32
MARKER_MAGIC = 0x4D41524B

PROJECT = Path(__file__).resolve().parent.parent
DEMO = PROJECT / "commit_demo"


def run(directory, *args):
    return subprocess.run(
        [str(DEMO), *args],
        cwd=directory,
        check=True,
        capture_output=True,
        text=True,
    ).stdout


def make_marker(sequence, slot):
    marker = bytearray(BLOCK_SIZE)

    struct.pack_into("<I", marker, 0, MARKER_MAGIC)
    struct.pack_into("<I", marker, 4, sequence)
    marker[8] = ord(slot)

    crc = zlib.crc32(marker[:9]) & 0xFFFFFFFF
    struct.pack_into("<I", marker, 9, crc)

    return marker


def main():
    if not DEMO.exists():
        raise SystemExit("Build commit_demo first.")

    with tempfile.TemporaryDirectory() as directory:
        run(directory, "init")
        run(directory, "stage", "Version one")
        run(directory, "commit")
        run(directory, "stage", "Version two")

        image_path = Path(directory) / "storage.img"
        baseline = image_path.read_bytes()

        # Version one is committed in B, generation 1.
        # The pending update targets A, generation 2, using marker A.
        new_marker = make_marker(2, "A")
        marker_offset = MARKER_A * BLOCK_SIZE

        for cut in range(BLOCK_SIZE + 1):
            image = bytearray(baseline)

            # Simulate writing the first 'cut' bytes of the new marker.
            image[marker_offset:marker_offset + cut] = new_marker[:cut]

            with image_path.open("wb") as image_file:
                image_file.write(image)
                image_file.flush()
                os.fsync(image_file.fileno())

            output = run(directory, "read").strip()

            if "Version one" not in output and "Version two" not in output:
                raise AssertionError(f"Cut {cut}: unexpected result: {output}")

        print(f"PASS: all {BLOCK_SIZE + 1} marker write boundaries recovered.")


if __name__ == "__main__":
    main()