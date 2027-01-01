"""Generate interleaved video/PCM AVI inputs with known sample values."""
from pathlib import Path
import shutil
import struct
import sys

from generate_fixtures import fnv

FIXTURES = Path(__file__).resolve().parent / "fixtures"


def chunk(tag, data):
    return tag + struct.pack("<I", len(data)) + data + bytes(len(data) % 2)


def stream(kind, handler, scale, rate, length, size, fmt):
    header = struct.pack("<4s4sIHH8I4h", kind, handler, 0, 0, 0, 0, scale, rate,
                         0, length, 0, 0xffffffff, size, 0, 0, 4, 4)
    return chunk(b"LIST", b"strl" + chunk(b"strh", header) + chunk(b"strf", fmt))


def avi(path, bits, channels, rate, seconds, *, playable=False, gap=0, lead=0):
    fps = 25
    frames = seconds * fps
    stride = channels * (bits // 8)
    header = struct.pack("<14I", 1000000 // fps, 0, 0, 0, frames, 0, 2, 0, 4, 4, 0, 0, 0, 0)
    rgb = struct.pack("<IiiHH6I", 40, 4, 4, 1, 24, 0, 48, 0, 0, 0, 0)
    wav = struct.pack("<HHIIHH", 1, channels, rate, rate * stride, stride, bits)
    picture = chunk(b"00db", bytes(48))
    codec = bytes(4)
    if playable:
        # A single solid 4x4 Microsoft Video 1 block for the player DXE.
        codec = b"MSVC"
        rgb = struct.pack("<IiiHH4s5I", 40, 4, 4, 1, 16, codec, 4, 0, 0, 0, 0)
        picture = chunk(b"00dc", b"\x1f\x80\0\0")
    streams = stream(b"vids", codec, 1, fps, frames, 0, rgb)
    streams += stream(b"auds", bytes(4), stride, rate * stride, seconds * rate, stride, wav)
    hdrl = chunk(b"LIST", b"hdrl" + chunk(b"avih", header) + streams)
    # Distinct signed values on each channel expose byte swaps and channel swaps.
    if bits == 24:
        audio = bytes(stride * (rate // fps))
        expected = None
    elif bits == 16:
        audio = b"".join(struct.pack("<hh", (i * 73 % 65536) - 32768,
                                     32767 - (i * 121 % 65536)) for i in range(rate // fps))
        expected = audio
    else:
        audio = bytes(i % 256 for i in range(rate // fps))
        expected = b"".join(struct.pack("<h", (v - 128) * 256) for v in audio)
    packet = picture + chunk(b"01wb", audio)
    packets = packet * frames
    if lead:
        # Some AVI muxers preload PCM before the first video packet and
        # maintain this lead until the last pictures catch up.
        packets = chunk(b"01wb", audio) * lead + packet * (frames - lead) + picture * lead
    if gap:
        # The card can prime five 50 ms periods. The sixth sits beyond
        # the decoder's 32-picture read-ahead limit.
        packets = (packet * 7 + picture * gap + chunk(b"01wb", audio) * gap
                   + packet * (frames - 7 - gap))
    movi = chunk(b"LIST", b"movi" + packets)
    path.write_bytes(chunk(b"RIFF", b"AVI " + hdrl + movi))
    if expected is None:
        return f"{path.name} 0 0 0 0"
    return f"{path.name} {rate} {channels} {rate * seconds} {fnv(expected * frames):08x}"


def main(directory):
    directory.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(FIXTURES / "audio.mpg", directory / "AUDIO.MPG")
    shutil.copyfile(FIXTURES / "mp3.avi", directory / "MP3.AVI")
    shutil.copyfile(FIXTURES / "cinepak.avi", directory / "SILENT.AVI")
    (directory / "BAD.MPG").write_bytes(b"not an MPEG stream")
    # Independent reference from ffmpeg -c:a mp2 -i audio.mpg -map 0:a -f s16le -
    mp2 = "AUDIO.MPG 44100 1 21888 4ce98b7d"
    mp3 = "MP3.AVI 44100 1 12672 1bc89eb6"
    stereo = avi(directory / "STEREO.AVI", 16, 2, 44100, 1)
    mono = avi(directory / "MONO.AVI", 8, 1, 22050, 1)
    long = avi(directory / "LONG.AVI", 16, 2, 44100, 20)
    unsupported = avi(directory / "PCM24.AVI", 24, 2, 44100, 1)
    rows = [mp2, mp3, stereo, mono, long, unsupported, "BAD.MPG 0 0 0 0", "SILENT.AVI 0 0 0 0",
            "MISSING.AVI 0 0 0 0", mp2, stereo]
    (directory / "CASES.TXT").write_text("\n".join(rows) + "\n", encoding="ascii")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
