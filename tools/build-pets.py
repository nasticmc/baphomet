"""Build selected Baphomet animal editions for existing PlatformIO board profiles."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys

from animal_catalogue import PET_EDITIONS, verify_catalogue

root = Path(__file__).resolve().parents[1]
editions = PET_EDITIONS
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("boards", nargs="+", help="PlatformIO web profile name(s)")
parser.add_argument("--edition", choices=(*editions, "all"), default="all")
parser.add_argument("--jobs", "-j", type=int, default=4)
parser.add_argument("--output", type=Path, default=root / ".pio/pets")
args = parser.parse_args()
for board in args.boards:
    if not board.endswith("_companion_radio_web") or not board.replace("_", "").replace("-", "").isalnum():
        parser.error(f"Expected a web companion environment name, got {board!r}")
for edition in editions if args.edition == "all" else [args.edition]:
    env = dict(os.environ, BAPHOMET_PETS=edition)
    dest = args.output / edition
    dest.mkdir(parents=True, exist_ok=True)
    for board in args.boards:
        print(f"Building {board} with {edition}", flush=True)
        folder = root / ".pio/build" / board
        subprocess.run([sys.executable, "-m", "platformio", "run", "-e", board, "-j", str(args.jobs),
                        "-t", "mergebin"], cwd=root, env=env, check=True)
        subprocess.run([sys.executable, "tools/check-ota.py", board], cwd=root, check=True)
        app = (folder / "firmware.bin").read_bytes()
        merged = (folder / "firmware-merged.bin").read_bytes()
        verify_catalogue(app, edition)
        if app not in merged:
            raise SystemExit(f"Merged image missing the current application for {board}")
        for suffix, data in [("", app), ("-merged", merged)]:
            (dest / f"baphomet-{board}{suffix}.bin").write_bytes(data)
    (dest / "SHA256SUMS").write_text("".join(
        f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n" for path in sorted(dest.glob("*.bin"))))
