"""Run the R3.3 regression on the host using locally supplied inputs only."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from adapt import patch
from pack import extract, pack

ROOT = Path(__file__).resolve().parent
ENGINE_SHA256 = "0b5a79f28a5a3572ecd5320bea2a59eec1fcd7290b79e2d010a0f0951d1cb243"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path, help="Path to the pinned PureDOOM.h")
    parser.add_argument("archive", type=Path, help="Your original shareware doom19s.zip")
    parser.add_argument("--cc", default="gcc", help="Native C compiler on PATH")
    args = parser.parse_args()
    if not __debug__:
        parser.error("Assertions are required. Run without -O.")
    if hashlib.sha256(args.engine.read_bytes()).hexdigest() != ENGINE_SHA256:
        parser.error("Unexpected engine version or line endings. See README.md.")
    wad = extract(args.archive)
    with TemporaryDirectory(prefix="bk-pico-r33-") as path:
        temp = Path(path)
        patch(args.engine, temp / "ported.h")
        (temp / "DOOM1.WAD").write_bytes(wad)
        (temp / "assets.bin").write_bytes(pack(wad))
        exe = temp / "bench.exe"
        sources = [ROOT / n for n in ("test.c", "game.c", "assets.c", "mix.c")]
        subprocess.run([args.cc, "-std=gnu11", "-O2", "-fwrapv",
                        "-fno-strict-aliasing", "-fsigned-char", "-I", temp,
                        *sources, "-o", exe, "-lm"], cwd=temp, check=True)
        subprocess.run([exe], cwd=temp, check=True, timeout=240)


if __name__ == "__main__":
    main()
