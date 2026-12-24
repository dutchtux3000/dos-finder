"""Stage DOS-safe fixtures and expected results without encoding media again."""
import json
from pathlib import Path
import shutil
import sys

sys.dont_write_bytecode = True
from run_probe import fli_frame, write_fli
from generate_fixtures import fnv


def main():
    destination = Path(sys.argv[1])
    destination.mkdir(parents=True, exist_ok=True)
    fixtures = Path(__file__).resolve().parent / "fixtures"
    expected = json.loads((fixtures / "expected.json").read_text())
    rows = []
    for name, facts in expected.items():
        target = name.upper()
        shutil.copyfile(fixtures / name, destination / target)
        rows.append((target, facts["frames"], facts["width"], facts["height"],
                     facts["has_audio"], facts["first_hash"], facts["last_hash"], facts["hash"]))
    for name, count, width, height in (("SHORT.FLI", 8, 320, 200),
                                      ("LONG.FLI", 512, 320, 200),
                                      ("LIMIT.FLI", 2, 640, 480)):
        write_fli(destination / name, count, width, height)
        first = fnv(fli_frame(width, height, 0)[1])
        last = fnv(fli_frame(width, height, count - 1)[1])
        rows.append((name, count, width, height, 0, first, last, 0))
    (destination / "BAD.AVI").write_bytes(b"not a movie\x00" * 32)
    (destination / "HEADER.FLI").write_bytes((destination / "SHORT.FLI").read_bytes()[:64])
    (destination / "EMPTY.MPG").write_bytes(b"")
    avi = (fixtures / "cinepak.avi").read_bytes()
    assert b"cvid" in avi
    (destination / "UNKNOWN.AVI").write_bytes(avi.replace(b"cvid", b"ZZZZ"))
    write_fli(destination / "WIDE.FLI", 2, 641, 200)
    write_fli(destination / "TALL.FLI", 2, 320, 481)
    with (destination / "CASES.TXT").open("w") as stream:
        for row in rows:
            stream.write(" ".join(map(str, row)) + "\n")


if __name__ == "__main__":
    main()
