#!/usr/bin/env python3

import subprocess
import tempfile
from pathlib import Path

BLOCK_SIZE = 512
SLOT_A = 30

PROJECT = Path(__file__).resolve().parent.parent
DEMO = PROJECT / "commit_demo"


def run(directory, *args, check=True):
    return subprocess.run(
        [str(DEMO), *args],
        cwd=directory,
        check=check,
        capture_output=True,
        text=True,
    )


def main():
    if not DEMO.exists():
        raise SystemExit("Build commit_demo first.")

    with tempfile.TemporaryDirectory() as directory:
        image_path = Path(directory) / "storage.img"

        # Establish generation 1 in slot B.
        run(directory, "init")
        run(directory, "stage", "Version one")
        run(directory, "commit")
        before_stage = image_path.read_bytes()

        # Generate a complete generation 2 record for slot A.
        run(directory, "stage", "Version two")
        after_stage = image_path.read_bytes()

        offset = SLOT_A * BLOCK_SIZE
        new_block = after_stage[offset:offset + BLOCK_SIZE]

        committed = 0
        rejected = 0

        for cut in range(BLOCK_SIZE + 1):
            image = bytearray(before_stage)

            # Only the first 'cut' bytes of the staged write reach storage.
            image[offset:offset + cut] = new_block[:cut]
            image_path.write_bytes(image)

            before_commit = run(directory, "read").stdout.strip()
            if "Version one" not in before_commit:
                raise AssertionError(
                    f"Cut {cut}: committed version changed: {before_commit}"
                )

            result = run(directory, "commit", check=False)
            after_commit = run(directory, "read").stdout.strip()

            if result.returncode == 0:
                committed += 1
                if "Version two" not in after_commit:
                    raise AssertionError(
                        f"Cut {cut}: commit succeeded but read: {after_commit}"
                    )
            else:
                rejected += 1
                if "Version one" not in after_commit:
                    raise AssertionError(
                        f"Cut {cut}: rejected update but read: {after_commit}"
                    )

        print(f"PASS: all {BLOCK_SIZE + 1} data write boundaries checked.")
        print(f"Valid staged records: {committed}; rejected: {rejected}.")


if __name__ == "__main__":
    main()