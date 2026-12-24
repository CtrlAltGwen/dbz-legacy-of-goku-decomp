"""Extract graphics from a local ALGP revision 0 cartridge dump."""

import argparse
import hashlib
import struct
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image

BASE = 0x08000000
SHA256 = "269fe6686faa216567c7f1ce4c173a515d9b67450473daaa0d59fce26d8597e7"
OUTPUT = Path(__file__).resolve().parents[1] / "assets"
BITMAPS = (
    0x080102FC,
    0x08010308,
    0x081F42C0,
    0x086D878C,
    0x086DE02C,
    0x086E25F0,
    0x086E6BEC,
    0x086EB1B0,
)
FONTS = (0x0815B340, 0x085EA904)


def word(rom, address):
    return struct.unpack_from("<I", rom, address - BASE)[0]


def palette(rom, address, count=16):
    return struct.unpack_from(f"<{count}H", rom, address - BASE)


def huffman(rom, o):
    head = struct.unpack_from("<I", rom, o)[0]
    bits, size = head & 15, head >> 8
    tree = o + 4
    pos = tree + (rom[tree] + 1) * 2
    node, out, acc, filled = tree + 1, bytearray(), 0, 0
    while len(out) < size:
        word = struct.unpack_from("<I", rom, pos)[0]
        pos += 4
        for b in range(31, -1, -1):
            bit = word >> b & 1
            n = rom[node]
            child = (node & ~1) + (n & 0x3F) * 2 + 2 + bit
            if n >> (7 - bit) & 1:  # Leaf node
                acc |= rom[child] << filled
                filled += bits
                if filled == 32:
                    out += struct.pack("<I", acc)
                    acc = filled = 0
                    if len(out) >= size:
                        break
                node = tree + 1
            else:
                node = child
    return bytes(out[:size])


def lz77(d):
    size, out, i = struct.unpack_from("<I", d)[0] >> 8, bytearray(), 4
    while len(out) < size:
        flags = d[i]
        i += 1
        for k in range(8):
            if len(out) >= size:
                break
            if flags & 0x80 >> k:
                n, disp = (d[i] >> 4) + 3, ((d[i] & 15) << 8 | d[i + 1]) + 1
                i += 2
                for _ in range(n):
                    out.append(out[-disp])
            else:
                out.append(d[i])
                i += 1
    return bytes(out)


def rle(d):
    size, out, i = struct.unpack_from("<I", d)[0] >> 8, bytearray(), 4
    while len(out) < size:
        f = d[i]
        i += 1
        if f & 0x80:
            out += bytes([d[i]]) * ((f & 0x7F) + 3)
            i += 1
        else:
            out += d[i : i + (f & 0x7F) + 1]
            i += (f & 0x7F) + 1
    return bytes(out[:size])


def unfilter(d, width):
    size = struct.unpack_from("<I", d)[0] >> 8
    out, prev = bytearray(), 0
    for i in range(4, 4 + size, width):
        prev = (prev + int.from_bytes(d[i : i + width], "little")) & (
            (1 << 8 * width) - 1
        )
        out += prev.to_bytes(width, "little")
    return bytes(out[:size])


def unpack(rom, address, flags):
    o = address - BASE
    d = huffman(rom, o) if flags & 16 else memoryview(rom)[o:]
    if flags & 8:
        d = lz77(d)
    if flags & 4:
        d = rle(d)
    if flags & 2:
        d = unfilter(d, 2)
    if flags & 1:
        d = unfilter(d, 1)
    return d


def untile(data, width, height, bpp=4, frames=1):
    """Arrange 8x8 tiles in scanline order, placing animation frames side by side."""
    if bpp == 4:
        data = bytes(n for byte in data for n in (byte & 15, byte >> 4))
    stride = width * frames
    pixels = bytearray(stride * height)
    for frame in range(frames):
        for y in range(height):
            row = y * stride + frame * width
            for x in range(0, width, 8):
                start = (
                    frame * width * height + (y // 8) * width * 8 + x * 8 + y % 8 * 8
                )
                pixels[row + x : row + x + 8] = data[start : start + 8]
    return bytes(pixels)


def save(path, width, height, pixels, colors, transparent=False):
    image = Image.frombytes("P", (width, height), pixels)
    image.putpalette(
        [(c >> shift & 31) * 255 // 31 for c in colors for shift in (0, 5, 10)]
    )
    if transparent:
        image.info["transparency"] = 0
    image.save(path)


def pictures(rom, root):
    screens = [0x085E9D20 + i * 12 for i in range(15)] + [0x081C678C, 0x081DE578]
    portraits = {word(rom, 0x0815A678 + 4 * i) for i in range(109)} - {0}
    for group, descriptors in [
        ("screens", screens),
        ("bitmaps", BITMAPS),
        ("fonts", FONTS),
        ("portraits", sorted(portraits)),
    ]:
        folder = root / group
        folder.mkdir()
        for address in descriptors:
            colors, data, flags = struct.unpack_from("<III", rom, address - BASE)
            raw = unpack(rom, data, flags)
            width, height, depth = {
                "fonts": (160, 120, 4),
                "portraits": (32, 32, 4),
            }.get(group, (240, 160, 8))
            pixels = raw if group == "bitmaps" else untile(raw, width, height, depth)
            save(
                folder / f"{address:08x}.png",
                width,
                height,
                pixels,
                palette(rom, colors, 1 << depth),
            )


def sprites(rom, root):
    folder = root / "sprites"
    folder.mkdir()
    definitions = [word(rom, 0x085E8824 + 4 * i) for i in range(84)]
    # Effect tables overlap, so their state counts cannot be inferred by subtraction.
    effects = {
        0x086F1A6C: 9,
        0x086F1DD8: 8,
        0x086F2114: 9,
        0x086F2140: 6,
        0x086F22BC: 3,
        0x086F2668: 10,
    }
    owners = {}
    for definition in definitions:
        owners.setdefault(word(rom, definition + 40), definition)
    tables = sorted(owners)
    ranges = [
        (a, b, owners[a]) for a, b in zip(tables, tables[1:] + [tables[-1] + 19 * 16])
    ]
    for definition, states in effects.items():
        table = word(rom, definition + 40)
        ranges.append((table, table + states * 16, definition))

    # Pixel blocks run to the next data object, combat table or EEPROM signature.
    boundaries = set(tables) | {0x086F46D4, 0x087E49FC}
    for definition in definitions + list(effects):
        boundaries.update((definition, word(rom, definition + 36)))
    sheets = {}
    for start, end, definition in ranges:
        for slot in range(start, end, 4):
            frame = word(rom, slot)
            if frame % 4 or not 0x080102F0 <= frame < 0x087E4A84:
                continue
            width, height, tiles, data = struct.unpack_from(
                "<HHB3xI", rom, frame - BASE + 4
            )
            if width not in (8, 16, 32, 64) or height not in (8, 16, 32, 64):
                continue
            if tiles * 64 != width * height or not 0x080102F0 <= data < 0x087E4A84:
                continue
            boundaries.update((frame, data))
            sheets.setdefault(data, (width, height, word(rom, definition + 36)))
    ordered = sorted(boundaries)
    for start, end in zip(ordered, ordered[1:]):
        if start not in sheets:
            continue
        width, height, colors = sheets[start]
        frames, remainder = divmod(end - start, width * height // 2)
        if remainder:
            continue
        pixels = untile(rom[start - BASE : end - BASE], width, height, frames=frames)
        save(
            folder / f"{start:08x}.png",
            width * frames,
            height,
            pixels,
            palette(rom, colors),
            True,
        )


def icons(rom, root):
    folder = root / "icons"
    folder.mkdir()
    headers = {}
    for i in range(38):
        item = 0x085E9DD4 + 24 * i
        headers.setdefault(
            word(rom, item + 8), struct.unpack_from("<HH", rom, item - BASE)
        )
    for i in range(4):
        headers.setdefault(word(rom, 0x0815BB30 + i * 4), (16, 16))
    for hud in (
        0x085E8974,
        0x085E8A20,
        0x085E8ACC,
        0x085E8B78,
        0x085E8D50,
        0x085E8CA4,
        0x085E8DFC,
    ):
        headers[hud] = (32 if hud == 0x085E8B78 else 16, 16)
    records = [(word(rom, a + 4), word(rom, a), w, h) for a, (w, h) in headers.items()]
    # Each beam has a vertical and horizontal variant. Use the map object's palette.
    for i in range(6):
        w, h = (32, 8) if i % 2 else (8, 32)
        records.append((0x086F1E04 + 128 * i, word(rom, 0x086F1A6C + 36), w, h))
    for data, colors, w, h in records:
        raw = rom[data - BASE : data - BASE + w * h // 2]
        save(
            folder / f"{data:08x}.png",
            w,
            h,
            untile(raw, w, h),
            palette(rom, colors),
            True,
        )


def layer_text(entries):
    def cell(v):
        if v & ~0xFFF:
            return f"0x{v:04x}"
        return str(v & 1023) + ("h" if v & 1024 else "") + ("v" if v & 2048 else "")

    return "".join(
        ",".join(cell(v) for v in entries[r * 30 : r * 30 + 30]) + "\n"
        for r in range(20)
    )


def maps(rom, root):
    common = palette(rom, 0x085EB120, 256)
    seen = set()
    for number in range(42):
        folder = root / "maps" / f"{number:02d}"
        folder.mkdir(parents=True)
        address = word(rom, 0x081F674C + 4 * number)
        cols, rows, width, height = struct.unpack_from("<4H", rom, address - BASE)
        colors = palette(rom, word(rom, address + 44), 256)
        (folder / "palette.txt").write_text(" ".join(f"{c:04x}" for c in colors) + "\n")
        for i, mode in enumerate(("walk", "flight", "beam")):
            mask = word(rom, address + 8 + 4 * i)
            if mask and mask not in seen:
                seen.add(mask)
                raw = rom[mask - BASE : mask - BASE + width * height // 8]
                image = Image.new("1", (width, height))
                image.putdata(
                    [255 * ((byte >> bit) & 1) for byte in raw for bit in range(8)]
                )
                image.save(folder / f"collision_{mode}.png")
        banks = word(rom, address + 24) - BASE
        count = max(rom[banks : banks + cols * rows])
        table = word(rom, address + 28)
        records = [word(rom, table + 4 * i) for i in range(count)] + [
            word(rom, address + 48)
        ]
        for record in records:
            if not record:
                continue
            data, flags = struct.unpack_from("<II", rom, record - BASE)
            if data in seen:
                continue
            seen.add(data)
            # Round up to full rows of 16 tiles, including the half tile in map 35.
            raw = unpack(rom, data, flags)
            size = (len(raw) + 1023) // 1024 * 1024
            pixels = untile(raw.ljust(size, b"\0"), 128, size // 128, 8)
            save(
                folder / f"tiles_{data:08x}.png",
                128,
                size // 128,
                pixels,
                common[:16] + colors[16:],
            )
        for layer in range(3):
            table = word(rom, address + 32 + 4 * layer)
            for cell in range(cols * rows):
                data = word(rom, table + 4 * cell)
                if data and data not in seen:
                    seen.add(data)
                    entries = struct.unpack_from("<600H", rom, data - BASE)
                    (folder / f"layer_{data:08x}.csv").write_text(layer_text(entries))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path, help="European ALGP revision 0 ROM")
    args = parser.parse_args()
    try:
        if args.rom.stat().st_size != 8388608:
            parser.error("Expected an 8 MiB ALGP revision 0 ROM.")
        rom = args.rom.read_bytes()
    except OSError as error:
        parser.error(str(error))
    if hashlib.sha256(rom).hexdigest() != SHA256:
        parser.error("ROM checksum mismatch. Expected ALGP revision 0.")
    if OUTPUT.exists():
        parser.error(f"Move {OUTPUT} before extracting again to preserve your edits.")
    with TemporaryDirectory(prefix=".extract-", dir=OUTPUT.parent) as temp:
        root = Path(temp)
        for extract in (pictures, sprites, icons, maps):
            extract(rom, root)
        count = sum(1 for _ in root.rglob("*.png"))
        if count != 1252:
            parser.error(f"Expected 1252 PNG files, found {count}.")
        root.rename(OUTPUT)
    print(f"Extracted {count} PNG files and map data to {OUTPUT}")


if __name__ == "__main__":
    main()
