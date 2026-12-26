"""Compile locally with Cuexis; only --play explicitly requests a window and sound."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
ENTRY = "assets/charts/chart_examples_Chart_v5_Gameplay_v3.cuexis.chart.json"
BASE = HERE / "chart_examples_Chart_v5_Gameplay_v3.source.cxc"
OUTPUT = HERE / "chart_examples_Chart_v5_Gameplay_v3.cxc"
CONFIG = ROOT / "tests/player/fixtures/realtime-carrier/frozen-resume-configuration.json"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin", type=Path, default=ROOT / "out/build/candidate-debug/bin")
    parser.add_argument("--play", action="store_true")
    args = parser.parse_args()
    suffix = ".exe" if os.name == "nt" else ""
    assembler = args.bin.resolve() / ("cuexis_gameplay_assemble" + suffix)
    player = args.bin.resolve() / ("cuexis_player" + suffix)
    for path in [BASE, assembler, *([CONFIG, player] if args.play else [])]:
        if not path.is_file():
            parser.error(f"missing {path}")
    with ZipFile(BASE) as z:
        if json.loads(z.read(ENTRY)) != json.loads((HERE / Path(ENTRY).name).read_bytes()):
            parser.error("source CXC differs from chart; rebuild via generate.py")
    command = [assembler, "beat-us", "--base", BASE, "--entry", ENTRY, "--output", OUTPUT,
               "--publish", "cxc", "--encoding", "capsule.5", "--test-only", "true"]
    result = subprocess.run(command, cwd=HERE, stdout=subprocess.PIPE)
    if result.returncode:
        sys.stdout.buffer.write(result.stdout)
        return result.returncode
    with ZipFile(OUTPUT) as z:
        project = json.loads(z.read("cuexis.project.json"))
        rows = project["extensions"]["cuexis.gameplay-entry.v2"]["entries"]
        selected = [r for r in rows if r["encoding"] == "capsule.5" and r["playback"]]
        if len(selected) != 1 or selected[0]["path"] not in z.namelist():
            parser.error("expected one compiled gameplay entry")
        entry = selected[0]["path"]
    print(OUTPUT, entry, flush=True)
    if not args.play:
        return 0
    command = [player, "--mode", "audio", "--cxc", OUTPUT, "--candidate-entry", entry,
               "--execution-test-only", "--gameplay-configuration", CONFIG,
               "--gameplay-config-budget", "4194304,128,1048576,1048576,262144",
               "--execution-tail-input-deadline", "64100000"]
    for code, key in zip((7, 9, 13, 14), "dfjk"):
        command.extend(["--gameplay-key", f"{code}:lane.{key}:domain.binding.one"])
    # Keep preferences separate from the user's normal profile, as in run_device_check.py.
    work = HERE / "local"
    work.mkdir(exist_ok=True)
    env = dict(os.environ, APPDATA=str(work), XDG_CONFIG_HOME=str(work))
    return subprocess.run(command, cwd=work, env=env).returncode


if __name__ == "__main__":
    sys.exit(main())
