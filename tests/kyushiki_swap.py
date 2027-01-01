"""Generate offline swatches or capture PRP /tests/updates frames on loopback."""
import argparse
from pathlib import Path
import struct
import zlib


def png(width, height, rgb):
    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data)))

    white = b"\xff\xff\xff"
    edge = min(80, width)
    top = b"\0" + rgb * edge + white * (width - edge)
    rows = top * 80 + (b"\0" + white * width) * (height - 80)
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def capture(width, height):
    from websockets.sync.client import connect

    with connect("ws://127.0.0.1:4173/prp", proxy=None) as ws:
        def snapshot(command=None):
            if command:
                ws.send(command + "\n")
            frames = []
            changed = False
            while True:
                line = ws.recv(timeout=5).strip()
                if line.startswith("ERROR"):
                    raise ValueError(line)
                if line == "CHANGED 0":
                    changed = True
                if line.startswith("FRAME "):
                    data = ws.recv(timeout=5)
                    fields = line.split()
                    assert fields[:3] == ["FRAME", "0", "png"]
                    assert len(data) == int(fields[5])
                    frames.append((fields[3:5] + fields[6:], data))
                if line.startswith("STATUS 0 0 "):
                    return changed, frames

        def full():
            changed, frames = snapshot("REFRESH 0 full")
            assert not changed and len(frames) == 1
            shape, data = frames[0]
            assert shape == [str(width), str(height)]
            return data

        for offer in [f"HELLO 1 {width} {height} 1.0", "FEATURES scroll multipage partial updates newpage",
                      "FORMATS png", "PREFER type png", "PREFER updates 4"]:
            ws.send(offer + "\n")
        snapshot("READY")
        snapshot("NAV 0 /tests/updates")
        snapshot("CLICK 0 140 32")
        red = full()
        for _ in range(10):
            changed, frames = snapshot()
            if changed and frames:
                assert len(frames) == 1 and frames[0][0] == ["80", "80", "0", "0"]
                blue = full()
                assert blue != red and full() == blue
                ws.send("QUIT\n")
                return red, frames[0][1], blue
        raise ValueError("No swatch update")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--live", action="store_true")
    args = parser.parse_args()
    args.directory.mkdir(parents=True, exist_ok=True)
    for screen, height in [(640, 379), (800, 499), (1024, 667)]:
        width = screen - 6 - 16  # Zoom margins, frame and vertical scrollbar.
        if args.live:
            frames = capture(width, height)
        else:
            frames = (png(width, height, b"\xff\0\0"), png(80, 80, b"\0\0\xff"),
                      png(width, height, b"\0\0\xff"))
        with (args.directory / f"S{screen}.DAT").open("wb") as out:
            for data in frames:
                assert 0 < len(data) <= 32768
                out.write(struct.pack("<I", len(data)))
                out.write(data)
        print("PRP live" if args.live else "Offline", width, height, *map(len, frames))


if __name__ == "__main__":
    main()
