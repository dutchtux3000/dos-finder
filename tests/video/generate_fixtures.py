"""Regenerate the small, original fixtures with a host ffmpeg (not needed to test).

Only patterns synthesized here are encoded. No downloaded/copyrighted media.
The reference hashes come from an independent ffmpeg CLI decode, not the probe.
"""
import json
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
FIXTURES = HERE / "fixtures"


def fnv(data, value=2166136261):
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def main():
    FIXTURES.mkdir(exist_ok=True)
    expected = {}
    with tempfile.TemporaryDirectory(prefix="finder-video-encode-") as temporary:
        for name, codec, width, height, pix in (
            ("mpeg1.mpg", "mpeg1video", 352, 240, "yuv420p"),
            ("small.mpg", "mpeg1video", 320, 240, "yuv420p"),
            ("cinepak.avi", "cinepak", 320, 240, "rgb24"),
            ("audio.mpg", "mpeg1video", 352, 240, "yuv420p"),
        ):
            path = FIXTURES / name
            args = ["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i",
                    f"testsrc2=size={width}x{height}:rate=25", "-frames:v", "12",
                    "-c:v", codec, "-threads", "1", "-pix_fmt", pix]
            if codec == "mpeg1video":
                args += ["-bf", "2", "-g", "12", "-q:v", "4"]
            if name == "audio.mpg":
                args[args.index("-frames:v"):args.index("-frames:v")] = [
                    "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=44100"]
                args += ["-t", "0.48", "-c:a", "mp2"]
            subprocess.run(args + [str(path)], check=True)
            raw = Path(temporary) / "frames.raw"
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-threads", "1",
                            "-idct", "simple", "-i", str(path), "-map", "0:v:0",
                            "-fps_mode", "passthrough", "-pix_fmt", pix,
                            "-f", "rawvideo", str(raw)], check=True)
            data = raw.read_bytes()
            size = width * height * (3 if pix == "rgb24" else 3 / 2)
            size = int(size)
            assert len(data) == 12 * size
            expected[name] = dict(width=width, height=height, pixel_format=pix,
                                  frames=12, has_audio=int(name == "audio.mpg"),
                                  first_hash=fnv(data[:size]),
                                  last_hash=fnv(data[-size:]), hash=fnv(data))
    (FIXTURES / "expected.json").write_text(json.dumps(expected, indent=2) + "\n")


if __name__ == "__main__":
    main()
