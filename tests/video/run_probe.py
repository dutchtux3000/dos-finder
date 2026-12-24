"""Exercise the pinned decoder with encoded files, failures, and bounded memory."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True

from generate_fixtures import fnv

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent


def fli_frame(width, height, index):
    # Full 6-bit palette plus a COPY chunk: changing both exposes stale palettes.
    shade = index % 3
    rgb = bytes(channel for color in range(256)
                for channel in ((color + shade) % 64, color % 64, (63 - color) % 64))
    palette = struct.pack("<IHHBB", 778, 11, 1, 0, 0) + rgb
    pixels = bytes([(index * 17) % 256]) * (width * height)
    copy = struct.pack("<IH", 6 + len(pixels), 16) + pixels
    chunks = palette + copy
    frame = struct.pack("<IHH8x", 16 + len(chunks), 0xF1FA, 2) + chunks
    # FFmpeg PAL8 stores little-endian ARGB, with 6-bit channels expanded to 8.
    rgba = bytes(channel for offset in range(0, len(rgb), 3)
                 for channel in (((rgb[offset + 2] << 2) | (rgb[offset + 2] >> 4)),
                                 ((rgb[offset + 1] << 2) | (rgb[offset + 1] >> 4)),
                                 ((rgb[offset] << 2) | (rgb[offset] >> 4)), 255))
    return frame, pixels + rgba


def write_fli(path, frames, width=320, height=200):
    header = bytearray(128)
    frame_size = len(fli_frame(width, height, 0)[0])
    struct.pack_into("<IHHHHHHI", header, 0, 128 + frames * frame_size,
                     0xAF11, frames, width, height, 8, 3, 2)
    with path.open("wb") as stream:
        stream.write(header)
        for index in range(frames):
            stream.write(fli_frame(width, height, index)[0])


def run(binary, paths, success=True):
    result = subprocess.run([str(binary), *map(str, paths)], capture_output=True,
                            text=True, timeout=90)
    assert result.returncode == (0 if success else 1), result.stderr + result.stdout
    rows = [json.loads(line) for line in result.stdout.splitlines()]
    assert len(rows) == len(paths), result.stdout
    for row in rows:
        assert row["live_bytes"] == 0, row
        assert row["fd_delta"] == 0, row
    return rows


def check_fli(row, count, width=320, height=200):
    assert row["result"] == 0 and row["frames"] == count, row
    assert (row["width"], row["height"], row["pixel_format"]) == (width, height, "pal8"), row
    assert row["first_hash"] == fnv(fli_frame(width, height, 0)[1]), row
    assert row["last_hash"] == fnv(fli_frame(width, height, count - 1)[1]), row
    assert row["monotonic"] and row["first_pts"] == 0, row
    assert abs(row["last_pts"] - (count - 1) * 2 / 70) < 0.000002, row


def main():
    binary = Path(sys.argv[1]).resolve()
    fixtures = HERE / "fixtures"
    expected = json.loads((fixtures / "expected.json").read_text())
    report = {}
    for name, facts in expected.items():
        rows = run(binary, [fixtures / name] * 8)
        for row in rows:
            assert row["result"] == 0, row
            for key, value in facts.items():
                assert row[key] == value, (name, key, row[key], value)
            assert row["monotonic"] and row["first_pts"] >= 0, row
            assert abs(row["last_pts"] - row["first_pts"] - 11 / 25) < 0.000002, row
        assert len({row["peak_bytes"] for row in rows}) == 1, rows
        report[name] = rows[0]

    with tempfile.TemporaryDirectory(prefix="finder-video-probe-") as temporary:
        directory = Path(temporary)
        short, long, boundary = [directory / name for name in ("short.fli", "long.fli", "limit.fli")]
        write_fli(short, 8)
        write_fli(long, 512)
        write_fli(boundary, 2, 640, 480)
        short_row, long_row, limit_row = run(binary, [short, long, boundary])
        check_fli(short_row, 8)
        check_fli(long_row, 512)
        check_fli(limit_row, 2, 640, 480)
        # Includes FFmpeg's packet buffers, reference frames and demux index.
        # A 32 MB file must not cause comparable retained decoder allocations.
        assert long.stat().st_size > 30 * 1024 * 1024
        assert long_row["peak_bytes"] <= short_row["peak_bytes"] + 256 * 1024, (short_row, long_row)
        assert long_row["peak_bytes"] < 8 * 1024 * 1024, long_row
        report.update(fli_short=short_row, fli_long=long_row, fli_limit=limit_row,
                      long_file_bytes=long.stat().st_size)
        bad = directory / "bad.avi"
        bad.write_bytes(b"not a movie\x00" * 32)
        truncated = directory / "header.fli"
        truncated.write_bytes(short.read_bytes()[:64])
        wide = directory / "wide.fli"
        write_fli(wide, 2, 641, 200)
        tall = directory / "tall.fli"
        write_fli(tall, 2, 320, 481)
        empty = directory / "empty.mpg"
        empty.write_bytes(b"")
        unsupported = directory / "unsupported.avi"
        avi = (fixtures / "cinepak.avi").read_bytes()
        assert b"cvid" in avi
        unsupported.write_bytes(avi.replace(b"cvid", b"ZZZZ"))
        missing = directory / "missing.mpg"
        for path in (bad, truncated, wide, tall, missing, empty, unsupported):
            rows = run(binary, [path, fixtures / "mpeg1.mpg"], success=False)
            assert rows[0]["result"] < 0, rows
            assert rows[1]["result"] == 0 and rows[1]["hash"] == expected["mpeg1.mpg"]["hash"], rows
        report["failure_recovery_cases"] = 7
    output = ROOT / "build/video-probe/results.json"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, indent=2) + "\n")
    print("PASS: MPEG-1, Cinepak, audio ignored, FLI palette/timing, 640x480 limit,")
    print("      reopen cleanup, invalid/missing/oversized input recovery, bounded memory")
    print(f"FLI file {report['long_file_bytes']} bytes; peak allocations "
          f"{short_row['peak_bytes']} -> {long_row['peak_bytes']} bytes")
    print(f"Report: {output}")


if __name__ == "__main__":
    main()
