"""Generate baseline and progressive JPEGs without an external encoder."""
from pathlib import Path
from struct import pack
import sys


def segment(marker, data):
    return bytes([255, marker]) + pack(">H", len(data) + 2) + data


def zeros(count):
    # A one-bit code for DC difference 0 or AC end-of-block. Pad with ones.
    return bytes(count // 8) + (bytes([255 >> (count % 8)]) if count % 8 else b"")


def details(blocks, baseline=False):
    # Vary the sign of the first AC coefficient. Code 0 introduces
    # seven magnitude bits, code 10 ends the block. Escape entropy FFs.
    dc = "0" if baseline else ""
    bits = "".join(dc + ("0100000010" if (i + i // 11) % 2 else "0011111110") for i in range(blocks))
    bits += "1" * (-len(bits) % 8)
    return int(bits, 2).to_bytes(len(bits) // 8, "big").replace(b"\xff", b"\xff\x00")


def jpeg(w, h, sampling, patterned=False, baseline=False):
    frame = pack(">BHHB", 8, h, w, len(sampling))
    dc = bytes([len(sampling)])
    ac = b""
    step = max(sampling)
    cols = (w + 8 * step - 1) // (8 * step)
    rows = (h + 8 * step - 1) // (8 * step)
    for channel, factor in enumerate(sampling, 1):
        frame += bytes([channel, factor * 17, 0])
        dc += bytes([channel, 0])
        if baseline:
            continue
        ac += segment(218, bytes([1, channel, 0, 1, 63, 0]))
        blocks = (((w * factor + 8 * step - 1) // (8 * step))
                  * ((h * factor + 8 * step - 1) // (8 * step)))
        ac += details(blocks) if patterned else zeros(blocks)
    table = bytes([1]) + bytes(16)
    ac_table = bytes([1, 1]) + bytes(14) + bytes([7, 0]) if patterned else table
    count = cols * rows * sum(x * x for x in sampling)
    if baseline:
        scan = segment(218, dc + bytes([0, 63, 0]))
        scan += details(count, True) if patterned else zeros(2 * count)
    else:
        scan = segment(218, dc + bytes(3)) + zeros(count) + ac
    return (b"\xff\xd8" + segment(219, bytes(1) + bytes([1]) * 64)
            + segment(192 if baseline else 194, frame)
            + segment(196, bytes([0]) + table + bytes([16]) + ac_table)
            + scan + b"\xff\xd9")


if __name__ == "__main__":
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "LARGE.JPG").write_bytes(jpeg(5464, 8192, [2, 1, 1]))
    (folder / "GRAY.JPG").write_bytes(jpeg(1601, 901, [1]))
    (folder / "RGB.JPG").write_bytes(jpeg(37, 19, [1, 1, 1]))
    (folder / "DETAIL.JPG").write_bytes(jpeg(53, 35, [2, 1, 1], patterned=True))
    (folder / "BASE.JPG").write_bytes(jpeg(3073, 2049, [2, 1, 1], baseline=True))
    (folder / "BDETAIL.JPG").write_bytes(jpeg(53, 35, [2, 1, 1], patterned=True, baseline=True))
    (folder / "STRIPS.JPG").write_bytes(jpeg(303, 389, [2, 1, 1], patterned=True))
    (folder / "BSTRIPS.JPG").write_bytes(jpeg(303, 389, [2, 1, 1], patterned=True, baseline=True))
