"""Replay successful DOS evidence, then reject one bad outcome per scenario."""

import argparse
import json
from pathlib import Path
import shutil
import tempfile

from smoke import CASES


def damage(case, name):
    drive = case.drive
    if name == "folders":
        (drive / "BRAVO").mkdir()
    elif name == "transfer":
        case.destination.write_bytes(b"truncated")
    elif name == "editor":
        case.note.write_bytes(b"sample\r\n")
    elif name == "zip":
        (case.note.parent / "TEXT.TXT").write_bytes(b"truncated")
    elif name == "settings":
        (drive / "FINDER.INI").write_bytes(b"pattern=0\r\n")
    elif name == "window":
        shutil.copyfile(case.folder / "moved.png", case.folder / "resized.png")
    elif name == "picture":
        case.image.write_bytes(b"changed")
    elif name == "installer":
        (drive / "FINDER/FINDER.EXE").write_bytes(b"truncated")
    elif name in ("sound", "lifetime"):
        log = drive / "FINDER.LOG"
        marker = b"sound SB16 summary:" if name == "sound" else b"App EDITOR.APP unload:"
        log.write_bytes(log.read_bytes().replace(marker, b"missing", 1))
    elif name in ("640x480", "800x600", "1024x768"):
        shutil.copyfile(case.folder / "06-quit.png", case.folder / "01-desktop.png")
    else:
        raise ValueError(f"add a negative check for {name}")


def check(folder, scenarios):
    results = json.loads((folder / "results.json").read_text())
    if {r["scenario"] for r in results if r["status"] == "PASS"} != set(scenarios):
        raise ValueError(f"expected a complete passing run in {folder}")
    for name, factory in scenarios.items():
        with tempfile.TemporaryDirectory() as temp:
            case = factory(Path(temp) / "scenario")
            # Reconstruct the expectations before replaying the guest's output.
            case.note.parent.mkdir(parents=True)
            case.note.touch()
            if name == "installer":
                for tree in ("APPS", "MODULES"):
                    shutil.copytree(folder / name / "c" / tree, case.drive / tree)
            case.prepare()
            case.folder.rename(Path(temp) / "inputs")
            shutil.copytree(folder / name, case.folder)
            if name == "zip":
                # ZIP entry timestamps vary with the run.
                case.before = case.archive.read_bytes()
            case.verify()
            damage(case, name)
            try:
                case.verify()
            except RuntimeError as error:
                print(f"{name} rejected: {error}")
            else:
                raise RuntimeError(f"{name} accepted a wrong result")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("smoke", type=Path)
    parser.add_argument("workflows", type=Path)
    parser.add_argument("ui_regression", type=Path)
    args = parser.parse_args()
    check(args.smoke, CASES["test-smoke"])
    check(args.workflows, CASES["test-workflows"])
    check(args.ui_regression, CASES["test-ui-regression"])
