"""Validate guest completion and each report after a clean emulator exit."""

import sys
from pathlib import Path


def check(directory, batch, report, expected="RESULT OK"):
    status = (directory / f"{batch}.STA").read_bytes().splitlines()
    if status == [b"START", b"FAIL"]:
        path = directory / report
        if path.is_file():
            sys.stderr.buffer.write(path.read_bytes())
        raise ValueError("guest returned a nonzero ERRORLEVEL")
    if status != [b"START", b"DONE"]:
        raise ValueError("missing guest start or completion marker")
    data = (directory / report).read_bytes().replace(b"\r\n", b"\n")
    sys.stdout.buffer.write(data)
    lines = data.splitlines()
    marker = expected.encode("ascii")
    if any(line.startswith(b"FAIL ") for line in lines):
        raise ValueError(f"{report} contains a failed check")
    markers = [line for line in lines if line.startswith(b"RESULT ") or line == marker]
    if markers != [marker] or not data.endswith(marker + b"\n"):
        raise ValueError(f"{report} requires exactly one final {expected} line")


if __name__ == "__main__":
    root = Path(sys.argv[1])
    try:
        check(root, *sys.argv[2:])
    except (OSError, ValueError) as error:
        sys.exit(f"DOS test failed in {root}: {error}")
