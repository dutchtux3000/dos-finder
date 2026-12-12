"""Generate a small mixed-mode CD image for the DOS CD Player test."""

import math
from pathlib import Path
import struct
import sys


def audio_sector(cycles):
    # A CD sector contains 588 stereo samples at 44.1 kHz.
    sector = bytearray()
    for i in range(588):
        sample = int(4000 * math.sin(i * 2 * math.pi * cycles / 588))
        sector.extend(struct.pack("<hh", sample, sample))
    return sector


def main():
    directory = Path(sys.argv[1])
    with (directory / "AUDIO.BIN").open("wb") as image:
        image.write(audio_sector(6) * (3 * 75))
        image.write(audio_sector(8) * (5 * 75))
        # A data track gives the last playable track a boundary before lead-out.
        image.write(bytes(2352 * 150))
    (directory / "AUDIO.CUE").write_text(
        'FILE "AUDIO.BIN" BINARY\n'
        '  TRACK 01 AUDIO\n'
        '    INDEX 01 00:00:00\n'
        '  TRACK 02 AUDIO\n'
        '    INDEX 01 00:03:00\n'
        '  TRACK 03 MODE1/2352\n'
        '    INDEX 01 00:08:00\n',
        encoding="ascii",
    )


if __name__ == "__main__":
    main()
