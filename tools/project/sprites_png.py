import csv
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).parent.parent
BASE, DATA, END = 0x08000000, 0x080102f0, 0x087e4a84
DEFINITIONS, COUNT = 0x085e8824, 84

EFFECTS = {
    0x086f1a6c: ('map-object', 9),
    0x086f1dd8: ('link-1', 8),
    0x086f2114: ('shot-strong', 9),
    0x086f2140: ('shot-medium', 6),
    0x086f22bc: ('shot-weak', 3),
    0x086f2668: ('link-2', 10),
}

def definitions(rom):

    return ([struct.unpack_from('<I', rom, DEFINITIONS + 4 * i - BASE)[0] for i in range(COUNT)]
            + list(EFFECTS))
OUT = ROOT / 'assets/sprites'
CSV = ROOT / 'data/sprites/blocks.csv'

def blocks(rom):

    def w(a):
        return struct.unpack_from('<I', rom, a - BASE)[0]

    def ok(a):
        return DATA <= a < END

    def frame(p):
        if not ok(p) or p % 4:
            return None
        width, height = struct.unpack_from('<HH', rom, p - BASE + 4)
        tiles, pixels = rom[p - BASE + 8], w(p + 12)
        if width in (8, 16, 32, 64) and height in (8, 16, 32, 64) and tiles * 64 == width * height and ok(pixels):
            return pixels, width, height
        return None

    defs = definitions(rom)[:COUNT]
    tables = sorted(set(w(d + 40) for d in defs))
    owners = {w(d + 40): i for i, d in reversed(list(enumerate(defs)))}
    objects, users = {}, {}
    for t, nxt in zip(tables, tables[1:] + [None]):
        size = (nxt or t + 19 * 16) - t
        objects[t] = size
        for a in range(t, t + size, 4):
            f = frame(w(a))
            if f:
                objects[w(a)] = 16
                pixels, width, height = f
                users.setdefault(pixels, (width, height, owners[t], (a - t) // 16, (a - t) // 4 % 4))
                objects.setdefault(pixels, 0)

    for n, (d, (_, states)) in enumerate(EFFECTS.items(), COUNT):
        t = w(d + 40)
        for a in range(t, t + 16 * states, 4):
            f = frame(w(a))
            if f:
                objects[w(a)] = 16
                pixels, width, height = f
                users.setdefault(pixels, (width, height, n, (a - t) // 16, (a - t) // 4 % 4))
                objects.setdefault(pixels, 0)
        defs = defs + [d]

    objects.setdefault(0x086f46d4, 32)

    objects.setdefault(0x087e49fc, 12)
    for d in defs:
        objects[d] = 44
        objects[w(d + 36)] = 32
    keys = sorted(objects)
    out = {}
    for a, b in zip(keys, keys[1:]):
        if a in users:
            width, height, *rest = users[a]
            step = width * height // 2
            if (b - a) % step == 0:
                out[a] = (b - a, width, height, *rest)
    return out

def to8(c):
    return tuple((c >> k & 31) * 255 // 31 for k in (0, 5, 10))

def to555(rgb):
    r, g, b = (round(v * 31 / 255) for v in rgb[:3])
    return r | g << 5 | b << 10

def decode(data, width, height, steps):

    sheet = width * steps
    out = bytearray(sheet * height)
    for s in range(steps):
        for y in range(height):
            for x in range(width):
                tile = (y // 8) * (width // 8) + x // 8
                b = data[s * width * height // 2 + tile * 32 + y % 8 * 4 + x % 8 // 2]
                out[y * sheet + s * width + x] = b >> 4 * (x % 2) & 15
    return out

def encode(indices, width, height, steps):
    out = bytearray(width * height * steps // 2)
    sheet = width * steps
    for s in range(steps):
        for y in range(height):
            for x in range(width):
                tile = (y // 8) * (width // 8) + x // 8
                out[s * width * height // 2 + tile * 32 + y % 8 * 4 + x % 8 // 2] |= \
                    indices[y * sheet + s * width + x] << 4 * (x % 2)
    return bytes(out)

def name(row):
    return f'{int(row["definition"]):02d}/state_{int(row["state"]):02d}_dir_{row["direction"]}_{row["address"].lower()}.png'

def extract():
    from PIL import Image
    rom = (ROOT / 'reference/eu.gba').read_bytes()
    found = blocks(rom)
    defs = definitions(rom)
    rows = []
    for a, (size, width, height, owner, state, direction) in sorted(found.items()):
        palette_at = struct.unpack_from('<I', rom, defs[owner] + 36 - BASE)[0]
        colors = struct.unpack_from('<16H', rom, palette_at - BASE)
        row = {'address': f'{a:08X}', 'bytes': size, 'width': width, 'height': height,
               'steps': size * 2 // (width * height), 'definition': owner, 'state': state,
               'direction': direction, 'palette': ''.join(f'{c & 0x7fff:04x}' for c in colors)}
        rows.append(row)
        steps = row['steps']
        im = Image.new('P', (width * steps, height))
        im.putpalette([v for c in colors for v in to8(c)])
        im.putdata(decode(rom[a - BASE:a - BASE + size], width, height, steps))
        path = OUT / name(row)
        path.parent.mkdir(parents=True, exist_ok=True)
        im.save(path, transparency=0, optimize=False)
    CSV.parent.mkdir(parents=True, exist_ok=True)
    with CSV.open('w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    print(f'assets/sprites : {len(rows)} sheets, {sum(r["bytes"] for r in rows)} pixel bytes')

def read(path, row):

    from PIL import Image
    width, height, steps = int(row['width']), int(row['height']), int(row['steps'])
    palette = [int(row['palette'][i:i + 4], 16) for i in range(0, 64, 4)]
    im = Image.open(path)
    if im.size != (width * steps, height):
        sys.exit(f'{path} : {im.width} × {im.height} instead of {width * steps} × {height}')
    if im.mode == 'P':
        flat = im.getpalette() or []
        mine = [to555(flat[i:i + 3]) for i in range(0, min(len(flat), 48), 3)]
        pixels = list(im.get_flattened_data())
        used = set(pixels)
        if max(used) > 15 or any(mine[i] != palette[i] for i in used if i):
            sys.exit(f'{path} : palette changed or color index above 15 ; '
                     'sprite palettes must remain unchanged')
        return pixels
    index = {}
    for i, c in enumerate(palette):
        index.setdefault(c, i)
    out = []
    for k, c in enumerate(im.convert('RGBA').get_flattened_data()):
        if c[3] < 128:
            out.append(0)
            continue
        color = to555(c)
        if color not in index:
            sys.exit(f'{path} : color {c[:3]} at ({k % im.width}, {k // im.width}) '
                     'missing from sprite palette')
        out.append(index[color])
    return out

def build():
    root = ROOT / 'build/sprites'
    root.mkdir(parents=True, exist_ok=True)
    with CSV.open(newline='') as f:
        rows = list(csv.DictReader(f))
    for row in rows:
        data = encode(read(OUT / name(row), row), int(row['width']), int(row['height']), int(row['steps']))
        assert len(data) == int(row['bytes'])
        target = root / f'{row["address"].lower()}.bin'
        if not target.exists() or target.read_bytes() != data:
            target.write_bytes(data)
    print(f'{len(rows)} sprite sheets')

if __name__ == '__main__':
    build() if '--build' in sys.argv else extract()
