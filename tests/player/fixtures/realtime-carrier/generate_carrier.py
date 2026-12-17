#!/usr/bin/env python3
"""Regenerate the S2 compiled-RPA carrier with the real T-13 compile/Writer path.

This is a test-side utility. It runs the env-gated Catch2 case added by
tests-patch.diff to tests/cxc/gameplay_package_playback_tests.cpp, which calls
cuexis::gameplay_packed::compilePreparedArtifact + encodeCompiledCapsule and
builds the CXC gameplay-entry v2 package with tools::compiledDirectoryRow.
Nothing here changes a product API, the Player CLI acceptance set, or an
installed header.
"""

import argparse
import hashlib
from pathlib import Path
import os
import subprocess
import sys


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--worktree",
        type=Path,
        required=True,
        help="clean worktree whose tests/cxc source contains the generator case",
    )
    parser.add_argument(
        "--build",
        type=Path,
        required=True,
        help="candidate-debug build directory (contains bin/cuexis_cxc_tests.exe)",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=Path(__file__).resolve().parent,
        help="output directory (default: this directory)",
    )
    args = parser.parse_args()

    executable = args.build / "bin" / ("cuexis_cxc_tests.exe" if os.name == "nt" else "cuexis_cxc_tests")
    if not executable.is_file():
        print(f"missing test executable: {executable}", file=sys.stderr)
        return 2
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    environment = os.environ.copy()
    environment["CUEXIS_S2_CARRIER_DIR"] = str(output)
    command = [str(executable), "s2_carrier_generate"]
    print("running:", " ".join(command))
    completed = subprocess.run(command, cwd=args.worktree, env=environment)
    if completed.returncode != 0:
        print(f"generator exited {completed.returncode}", file=sys.stderr)
        return completed.returncode

    names = [
        "gameplay.capsule.5",
        "gameplay-packed.capsule.5",
        "candidate.cxc",
        "gameplay-configuration.json",
    ]
    for name in names:
        path = output / name
        print(f"{sha256(path)}  {name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
