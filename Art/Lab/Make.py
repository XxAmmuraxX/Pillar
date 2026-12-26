"""Builds a place of the look lab and puts it into the project: python Make.py Hallway [--quick]

--quick makes the pictures half as large, for a first look. --keep-out only writes the .glb file. The files in between are in
out/, which git ignores. Pictures are only made again when their formula has changed. See README.md."""

import argparse
import importlib
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
START = time.time()


def say(*words):
    print(f"{time.time() - START:6.1f} s ", *words, flush=True)


def bring_in(file, name):
    """Files that are there already keep their IDs. A lab that runs shows the new ones a moment later."""
    tools = sorted([*ROOT.glob("bin/*/ImportModel/ImportModel.exe"), *ROOT.glob("bin/*/ImportModel/ImportModel")], key=lambda path: path.stat().st_mtime)
    if not tools:
        say("Not imported: build the target ImportModel first.")
        return
    done = subprocess.run([str(tools[-1]), str(file), str(ROOT / "Sandbox" / "assets"), f"models/Lab/{name}"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    if done.returncode:
        sys.exit(done.stdout[-3000:])
    say(*done.stdout.strip().splitlines()[-1:])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("place", nargs="+")
    parser.add_argument("--quick", action="store_true")
    parser.add_argument("--keep-out", action="store_true")
    options = parser.parse_args()
    for name in options.place:
        folder = HERE / "out" / name
        folder.mkdir(parents=True, exist_ok=True)
        model = importlib.import_module(name).build()
        model.write(folder, options.quick, say)
        if not options.keep_out:
            bring_in(folder / f"{name}.glb", name)
