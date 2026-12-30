#!/usr/bin/env python3

import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

BLOCK_SIZE = 512
SLOT_A = 30
MARKER_A = 32
MARKER_MAGIC = 0x4D41524B

PROJECT = Path(__file__).resolve().parent.parent
CLIENT = PROJECT / "recovery_client"


def run(directory, *args, check=True):
    return subprocess.run(
        [str(CLIENT), *args],
        cwd=directory,
        check=check,
        capture_output=True,
        text=True,
    )


def read_value(directory):
    return run(directory, "read").stdout.strip()


def make_marker(sequence, slot):
    marker = bytearray(BLOCK_SIZE)

    struct.pack_into("<I", marker, 0, MARKER_MAGIC)
    struct.pack_into("<I", marker, 4, sequence)
    marker[8] = ord(slot)
    struct.pack_into("<I", marker, 9, zlib.crc32(marker[:9]) & 0xFFFFFFFF)

    return marker


def assert_contains(output, expected, context):
    if expected not in output:
        raise AssertionError(f"{context}: expected {expected!r}, got {output!r}")


def main():
    if not CLIENT.exists():
        raise SystemExit("Build recovery_client first.")

    with tempfile.TemporaryDirectory() as directory:
        image_path = Path(directory) / "storage.img"

        run(directory, "init", "Initial")
        run(directory, "stage", "Version one")
        run(directory, "commit")

        # Version one is now committed in slot B, generation 1.
        before_stage = image_path.read_bytes()

        run(directory, "stage", "Version two")
        after_stage = image_path.read_bytes()

        data_offset = SLOT_A * BLOCK_SIZE
        staged_block = after_stage[data_offset:data_offset + BLOCK_SIZE]

        # Simulate every prefix length of the staged data write.
        for cut in range(BLOCK_SIZE + 1):
            image = bytearray(before_stage)
            image[data_offset:data_offset + cut] = staged_block[:cut]
            image_path.write_bytes(image)

            assert_contains(read_value(directory), "Version one",
                            f"data cut {cut} before commit")

            result = run(directory, "commit", check=False)
            expected = "Version two" if result.returncode == 0 else "Version one"
            assert_contains(read_value(directory), expected,
                            f"data cut {cut} after commit")

        print(f"PASS: {BLOCK_SIZE + 1} interrupted data writes.")

        # Restore the complete staged record, then simulate an interrupted
        # generation-2 marker write to marker A.
        new_marker = make_marker(2, "A")
        marker_offset = MARKER_A * BLOCK_SIZE

        for cut in range(BLOCK_SIZE + 1):
            image = bytearray(after_stage)
            image[marker_offset:marker_offset + cut] = new_marker[:cut]
            image_path.write_bytes(image)

            output = read_value(directory)

            if "Version one" not in output and "Version two" not in output:
                raise AssertionError(
                    f"marker cut {cut}: unexpected result: {output}"
                )

        print(f"PASS: {BLOCK_SIZE + 1} interrupted marker writes.")

        # Check that corrupted staged data cannot be committed.
        image = bytearray(after_stage)
        image[data_offset + 8] ^= 1
        image_path.write_bytes(image)

        result = run(directory, "commit", check=False)
        if result.returncode == 0:
            raise AssertionError("Corrupted stage was committed")

        assert_contains(read_value(directory), "Version one",
                        "after corrupted stage")
        print("PASS: corrupted staged record rejected.")

        # A second commit without staging another generation must fail.
        image_path.write_bytes(after_stage)
        run(directory, "commit")
        result = run(directory, "commit", check=False)

        if result.returncode == 0:
            raise AssertionError("Stale record was committed")

        assert_contains(read_value(directory), "Version two",
                        "after stale commit")
        print("PASS: stale commit rejected.")

    print("\nAll recovery module scenarios passed.")


if __name__ == "__main__":
    main()