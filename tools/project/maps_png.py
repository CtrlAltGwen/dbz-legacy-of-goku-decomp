import csv
import hashlib
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).parent.parent
BASE, MAPS, COMMON_PALETTE = 0x08000000, 0x081f674c, 0x085eb120
OUT = ROOT / 'assets/maps'
DATA = ROOT / 'data/maps'
COLLISIONS = ('walk', 'flight', 'beam')
FIELDS = ['kind', 'address', 'map', 'file', 'bytes', 'width', 'height', 'compression', 'fingerprint']

def objects(rom):

    def w(a):
        return struct.unpack_from('<I', rom, a - BASE)[0]
    out, seen = [], set()

    def add(kind, address, card, name, size, **more):
        if address in seen:
            return
        seen.add(address)
        out.append(dict(kind=kind, address=f'{address:08X}', map=card,
                        file=f'map_{card:02d}/{name}', bytes=size, **more))
    from images import unpack
    from trace_data import huffman_end, lz77_end, rle_end
    for card in range(42):
        a = w(MAPS + 4 * card)
        sx, sy, tw, th = struct.unpack_from('<4H', rom, a - BASE)
        for k in range(3):
            p = w(a + 8 + 4 * k)
            if p:
                add('collision', p, card, f'collision_{COLLISIONS[k]}.png', tw * th // 8, width=tw, height=th)
        banks = [rom[w(a + 24) - BASE + j] for j in range(sx * sy)]
        records = [w(w(a + 28) + 4 * b) for b in range(max(banks))] + [w(a + 48)]
        for r in records:
            if not r:
                continue
            data, flags = w(r), w(r + 4)
            first = 16 if flags & 16 else 8 if flags & 8 else 4
            end = BASE + {16: huffman_end, 8: lz77_end, 4: rle_end}[first](data - BASE)

            tiles = unpack(rom, data, flags)
            add('tiles', data, card, f'tiles_{data:08x}.png', end - data, width=(len(tiles) + 63) // 64,
                height=len(tiles), compression=flags, fingerprint=hashlib.sha1(tiles).hexdigest())
        for layer in range(3):
            for j in range(sx * sy):
                p = w(w(a + 32 + 4 * layer) + 4 * j)
                if p:
                    add('layer', p, card, f'layer_{p:08x}.csv', 1200)
        add('palette', w(a + 44), card, 'palette.txt', 512)
    return out

def to8(c):
    return tuple((c >> k & 31) * 255 // 31 for k in (0, 5, 10))

def to555(rgb):
    r, g, b = (round(v * 31 / 255) for v in rgb[:3])
    return r | g << 5 | b << 10

def palette_text(colors):
    return ('# 256 colors BGR555 (bit 15 preserved), 16 per row\n'
            + ''.join(' '.join(f'{c:04x}' for c in colors[i:i + 16]) + '\n' for i in range(0, 256, 16)))

def read_palette(path):
    words = [int(v, 16) for line in path.read_text().splitlines()
             if line.strip() and not line.startswith('#') for v in line.split()]
    if len(words) != 256 or max(words) > 0xffff:
        sys.exit(f'{path} : 256 colors expected as four hexadecimal digits each')
    return words

def shown(card_palette, common):

    return [c & 0x7fff for c in common[:16] + card_palette[16:]]

def layer_text(entries):
    def cell(v):
        if v & ~0xfff:
            return f'0x{v:04x}'
        return str(v & 1023) + ('h' if v & 1024 else '') + ('v' if v & 2048 else '')
    return ''.join(','.join(cell(v) for v in entries[r * 30:r * 30 + 30]) + '\n' for r in range(20))

def read_layer(path):
    rows = [line.split(',') for line in path.read_text().splitlines() if line.strip()]
    if len(rows) != 20 or any(len(r) != 30 for r in rows):
        sys.exit(f'{path} : 20 rows of 30 cells expected')
    out = []
    for y, row in enumerate(rows):
        for x, cell in enumerate(row):
            cell = cell.strip()
            try:
                if cell.startswith('0x'):
                    out.append(int(cell, 16))
                    continue
                n = cell.rstrip('hv')
                v = int(n)
                assert 0 <= v < 1024
                out.append(v | (1024 if 'h' in cell[len(n):] else 0) | (2048 if 'v' in cell[len(n):] else 0))
            except (ValueError, AssertionError):
                sys.exit(f'{path} : case {cell!r} in row {y + 1}, column {x + 1}')
    return out

def tiles_image(tiles, palette):
    from PIL import Image
    n = (len(tiles) + 63) // 64
    tiles = tiles + bytes(n * 64 - len(tiles))
    im = Image.new('P', (128, (n + 15) // 16 * 8))
    im.putpalette([v for c in palette for v in to8(c)])
    pixels = bytearray(im.width * im.height)
    for t in range(n):
        for y in range(8):
            row = (t // 16 * 8 + y) * 128 + t % 16 * 8
            pixels[row:row + 8] = tiles[t * 64 + y * 8:t * 64 + y * 8 + 8]
    im.putdata(pixels)
    return im

def read_tiles(path, count, palette):
    from PIL import Image
    im = Image.open(path)
    if im.size != (128, (count + 15) // 16 * 8):
        sys.exit(f'{path} : {im.width} × {im.height} instead of 128 × {(count + 15) // 16 * 8} ({count} tiles)')
    if im.mode == 'P':

        pixels = list(im.get_flattened_data())
    else:
        index = {}
        for i, c in enumerate(palette):
            index.setdefault(c, i)
        pixels = []
        for k, c in enumerate(im.convert('RGBA').get_flattened_data()):
            if c[3] < 128:
                pixels.append(0)
            elif to555(c) in index:
                pixels.append(index[to555(c)])
            else:
                sys.exit(f'{path} : color {c[:3]} at ({k % 128}, {k // 128}) missing from map palette')
    out = bytearray(count * 64)
    for t in range(count):
        for y in range(8):
            row = (t // 16 * 8 + y) * 128 + t % 16 * 8
            out[t * 64 + y * 8:t * 64 + y * 8 + 8] = bytes(pixels[row:row + 8])
    return bytes(out)

def collision_bits(data, w, h):
    return [data[j // 8] >> j % 8 & 1 for j in range(w * h)]

def extract():
    from PIL import Image
    from images import unpack
    rom = (ROOT / 'reference/eu.gba').read_bytes()
    rows = objects(rom)
    common = list(struct.unpack_from('<256H', rom, COMMON_PALETTE - BASE))
    (DATA / 'palette_shared.txt').write_text(palette_text(common))
    palettes = {}
    for r in rows:
        if r['kind'] == 'palette':
            a = int(r['address'], 16)
            palettes[r['map']] = list(struct.unpack_from('<256H', rom, a - BASE))
    for r in rows:
        a, size = int(r['address'], 16), r['bytes']
        path = OUT / r['file']
        path.parent.mkdir(parents=True, exist_ok=True)
        if r['kind'] == 'palette':
            path.write_text(palette_text(palettes[r['map']]))
        elif r['kind'] == 'layer':
            path.write_text(layer_text(struct.unpack_from('<600H', rom, a - BASE)))
        elif r['kind'] == 'collision':
            bits = collision_bits(rom[a - BASE:a - BASE + size], r['width'], r['height'])
            im = Image.new('1', (r['width'], r['height']))
            im.putdata([255 * b for b in bits])
            im.save(path)
        else:
            tiles_image(unpack(rom, a, r['compression']), shown(palettes[r['map']], common)).save(path)
            (DATA / 'compressed').mkdir(parents=True, exist_ok=True)
            (DATA / 'compressed' / f'{a:08x}.bin').write_bytes(rom[a - BASE:a - BASE + size])
    with (DATA / 'graphics.csv').open('w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=FIELDS)
        writer.writeheader()
        writer.writerows(rows)
    kinds = {}
    for r in rows:
        kinds[r['kind']] = kinds.get(r['kind'], 0) + 1
    print(f'assets/maps : {kinds}, {sum(r["bytes"] for r in rows)} bytes')

def build():
    from images import lz77_encode
    root = ROOT / 'build/maps'
    root.mkdir(parents=True, exist_ok=True)
    with (DATA / 'graphics.csv').open(newline='') as f:
        rows = list(csv.DictReader(f))
    common = read_palette(DATA / 'palette_shared.txt')
    palettes = {r['map']: read_palette(OUT / r['file']) for r in rows if r['kind'] == 'palette'}
    ld, changed = ['/* Compression of tilesets (tools/maps_png.py --build). */'], 0
    for r in rows:
        path, a = OUT / r['file'], r['address'].lower()
        if r['kind'] == 'palette':
            data = struct.pack('<256H', *palettes[r['map']])
        elif r['kind'] == 'layer':
            data = struct.pack('<600H', *read_layer(path))
        elif r['kind'] == 'collision':
            from PIL import Image
            w, h = int(r['width']), int(r['height'])
            im = Image.open(path)
            if im.size != (w, h):
                sys.exit(f'{path} : {im.width} × {im.height} instead of {w} × {h} (one pixel per tile)')
            bits = [1 if v > 127 else 0 for v in im.convert('L').get_flattened_data()]
            data = bytes(sum(bits[i + k] << k for k in range(8)) for i in range(0, w * h, 8))
        else:
            tiles = read_tiles(path, int(r['width']), shown(palettes[r['map']], common))[:int(r['height'])]
            if hashlib.sha1(tiles).hexdigest() == r['fingerprint']:
                data, flags = (DATA / 'compressed' / f'{a}.bin').read_bytes(), int(r['compression'])
            else:
                data, flags, changed = lz77_encode(tiles), 8, changed + 1
            ld.append(f'tiles_{a}_compression = {flags};')
        target = root / f'{a}.bin'
        if not target.exists() or target.read_bytes() != data:
            target.write_bytes(data)
    (ROOT / 'build/maps.ld').write_text('\n'.join(ld) + '\n')
    print(f'{len(rows)} map graphics, {changed} tilesets reencoded'
          + (' : use make FLEXIBLE=1 if data no longer fits' if changed else ''))

if __name__ == '__main__':
    sys.path.insert(0, str(Path(__file__).parent))
    build() if '--build' in sys.argv else extract()
