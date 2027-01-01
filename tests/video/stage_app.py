"""Private drive for the native and linked Video Player tests."""
from pathlib import Path
import shutil
import struct
import sys
import zipfile

from audio_cases import avi
from run_probe import HERE, fli_frame, write_fli


def long_flic(path, magic, bits, delay):
    """Match the midpoint to frame zero and the last picture to frame 50."""
    def frame(i):
        if bits == 8:
            return fli_frame(32, 24, i)[0]
        pixels = struct.pack("<H", (0xf800, 0x07e0, 0x001f)[i]) * (32 * 24)
        copy = struct.pack("<IH", 6 + len(pixels), 26) + pixels
        return struct.pack("<IHH8x", 16 + len(copy), 0xf1fa, 1) + copy

    first, last, other = map(frame, range(3))
    header = bytearray(128)
    struct.pack_into("<IHHHHHHI", header, 0, 128 + 150 * len(first),
                     magic, 150, 32, 24, bits, 3, delay)
    with path.open("wb") as stream:
        stream.write(header)
        for i in range(150):
            stream.write(first if i in (0, 75) else last if i in (50, 149) else other)


def stage_mpeg(drive):
    """Reuse our 12-picture pattern for raw and sparsely timestamped MPEG."""
    data = bytearray((HERE / "fixtures" / "mpeg1.mpg").read_bytes())
    timestamps = []
    video = bytearray()
    start = 0
    while (pos := data.find(bytes.fromhex("000001e0"), start)) >= 0:
        payload = pos + 6
        start = payload + int.from_bytes(data[pos + 4:payload], "big")
        header = {0x0F: 1, 0x21: 5, 0x31: 10}[data[payload]]
        if header > 1:
            timestamps.append((payload, header))
        video.extend(data[payload + header:start])
    assert video.count(bytes.fromhex("00000100")) == 12
    (drive / "RAW.M1V").write_bytes(video * 14)

    # Replace the last five PES timestamps with MPEG-1 stuffing followed
    # by the no-timestamp marker. All picture data and offsets stay intact.
    for offset, size in timestamps[-5:]:
        data[offset:offset + size] = bytes([0xff]) * (size - 1) + bytes([0x0f])
    (drive / "SPARSE.MPG").write_bytes(data)


drive = Path(sys.argv[1])
drive.mkdir(parents=True, exist_ok=True)
for name in ("audio.mpg", "cinepak.avi", "mp3.avi"):
    shutil.copyfile(HERE / "fixtures" / name, drive / name.upper())
avi(drive / "PCM.AVI", 16, 2, 48000, 1, playable=True)
avi(drive / "EXCESS.AVI", 16, 2, 22050, 2, playable=True, lead=30)
avi(drive / "LEAD.AVI", 16, 2, 22050, 1, playable=True, lead=18)
avi(drive / "GAP.AVI", 16, 2, 48000, 2, playable=True, gap=38)
avi(drive / "PCM24.AVI", 24, 2, 44100, 1, playable=True)
stage_mpeg(drive)
long_flic(drive / "LONG.FLI", 0xaf11, 8, 7)
long_flic(drive / "LONG.FLC", 0xaf12, 8, 100)
long_flic(drive / "RATE.FLC", 0xaf12, 8, 30)
long_flic(drive / "LONG.FLX", 0xaf44, 16, 100)
write_fli(drive / "TEST.FLI", 8)
write_fli(drive / "LIMIT.FLI", 2, 800, 600)
write_fli(drive / "BIG.FLI", 2, 801)
write_fli(drive / "TALL.FLI", 2, 320, 601)
(drive / "BAD.AVI").write_bytes(b"not video")
with zipfile.ZipFile(drive / "FILM.ZIP", "w", zipfile.ZIP_DEFLATED) as archive:
    archive.write(drive / "TEST.FLI", "TEST.FLI")

# DOSBox mounts the staged directory through MSCDEX. Linux uses a sibling
# drive with the platform's CD marker.
cd = Path(sys.argv[2])
cd.mkdir(parents=True, exist_ok=True)
if cd.parent == drive.parent:
    cd.with_suffix(".CD").touch()
shutil.copyfile(drive / "AUDIO.MPG", cd / "MOVIE.MPG")
