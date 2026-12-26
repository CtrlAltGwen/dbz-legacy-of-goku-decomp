import csv
import hashlib
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).parent.parent
BASE, TABLE, ENTRIES = 0x08000000, 0x0815a678, 109
OUT = ROOT / 'assets/portraits'
DATA = ROOT / 'data/portraits'

def portraits(rom):

    from trace_data import huffman_end, lz77_end, rle_end

    def w(a):
        return struct.unpack_from('<I', rom, a - BASE)[0]
    users = {}
    for i in range(ENTRIES):
        d = w(TABLE + 4 * i)
        if d:
            users.setdefault(d, []).append(i)
    out = []
    for d, speakers in sorted(users.items()):
        palette, data, flags = w(d), w(d + 4), w(d + 8)
        first = 16 if flags & 16 else 8 if flags & 8 else 4
        end = BASE + {16: huffman_end, 8: lz77_end, 4: rle_end}[first](data - BASE)
        out.append((d, palette, data, end, flags, speakers))
    return out

def pixel_index(x, y):
    return (y // 8 * 4 + x // 8) * 32 + y % 8 * 4 + x % 8 // 2

def to_indices(raw):
    return [raw[pixel_index(x, y)] >> 4 * (x & 1) & 15 for y in range(32) for x in range(32)]

def to_raw(indices):
    out = bytearray(512)
    for y in range(32):
        for x in range(32):
            out[pixel_index(x, y)] |= indices[y * 32 + x] << 4 * (x & 1)
    return bytes(out)

def fingerprint(colors):
    return hashlib.sha1(struct.pack(f'<{len(colors)}H', *colors)).hexdigest()

def read_png(path):
    from PIL import Image
    from images import to555
    im = Image.open(path)
    if im.size != (32, 32):
        sys.exit(f'{path} : {im.width} × {im.height} instead of 32 × 32')
    if im.mode == 'P':
        flat = im.getpalette() or []
        palette = [to555(flat[i:i + 3]) for i in range(0, min(len(flat), 48), 3)]
        pixels = list(im.get_flattened_data())
        if max(pixels) > 15:
            sys.exit(f'{path} : index {max(pixels)} ; 16 colors maximum')
        return pixels, palette + [0] * (16 - len(palette))
    pixels = [to555(c) for c in im.convert('RGB').get_flattened_data()]
    palette = list(dict.fromkeys(pixels))
    if len(palette) > 16:
        sys.exit(f'{path} : {len(palette)} colors (5 bits per channel), 16 maximum')
    index = {c: i for i, c in enumerate(palette)}
    return [index[c] for c in pixels], palette + [0] * (16 - len(palette))

def file_name(d, speakers):
    from texts import SPEAKERS, slug
    return f'{d:08x}-{slug(SPEAKERS.get(speakers[0], "")) or "extra"}.png'

def extract():
    from PIL import Image
    from images import unpack, to8
    rom = (ROOT / 'reference/eu.gba').read_bytes()
    rows = []
    for d, palette, data, end, flags, speakers in portraits(rom):
        colors = [c & 0x7fff for c in struct.unpack_from('<16H', rom, palette - BASE)]
        indices = to_indices(unpack(rom, data, flags))
        name = file_name(d, speakers)
        OUT.mkdir(parents=True, exist_ok=True)
        im = Image.new('P', (32, 32))
        im.putpalette([v for c in colors for v in to8(c)])
        im.putdata(indices)
        im.save(OUT / name)
        (DATA / 'compressed').mkdir(parents=True, exist_ok=True)
        (DATA / 'compressed' / f'{d:08x}.bin').write_bytes(rom[data - BASE:end - BASE])
        (DATA / 'compressed' / f'{d:08x}.pal').write_bytes(rom[palette - BASE:palette - BASE + 32])
        rows.append([f'{d:08X}', name, flags, fingerprint([colors[i] for i in indices]),
                     ' '.join(map(str, speakers))])
    with (DATA / 'originaux.csv').open('w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['descriptor', 'file', 'compression', 'fingerprint', 'speakers'])
        writer.writerows(rows)
    print(f'assets/portraits : {len(rows)} portraits')

def build():
    from images import lz77_encode
    root = ROOT / 'build/portraits'
    root.mkdir(parents=True, exist_ok=True)
    with (DATA / 'originaux.csv').open(newline='') as f:
        rows = list(csv.DictReader(f))
    ld, changed = ['/* Compression of portraits (tools/portraits.py --build). */'], 0
    for r in rows:
        d = r['descriptor'].lower()
        indices, palette = read_png(OUT / r['file'])
        if fingerprint([palette[i] for i in indices]) == r['fingerprint']:
            data = (DATA / 'compressed' / f'{d}.bin').read_bytes()
            pal = (DATA / 'compressed' / f'{d}.pal').read_bytes()
            flags = int(r['compression'])
        else:
            data, pal, flags = lz77_encode(to_raw(indices)), struct.pack('<16H', *palette), 8
            changed += 1
        for ext, content in (('bin', data), ('pal', pal)):
            target = root / f'{d}.{ext}'
            if not target.exists() or target.read_bytes() != content:
                target.write_bytes(content)
        ld.append(f'portrait_{d}_compression = {flags};')
    (ROOT / 'build/portraits.ld').write_text('\n'.join(ld) + '\n')
    print(f'{len(rows)} portraits, {changed} modified'
          + (' : use make FLEXIBLE=1 if data no longer fits' if changed else ''))

if __name__ == '__main__':
    sys.path.insert(0, str(Path(__file__).parent))
    build() if '--build' in sys.argv else extract()
