import csv, struct, sys, zlib
from pathlib import Path

ROOT = Path(__file__).parent.parent
ROM = ROOT / 'reference/eu.gba'
OUT = ROOT / 'assets/images'
TABLE = 0x085e9d20
NAMES = {
    0x085e9d20: 'kame-house',
    0x085e9d2c: 'snake-way',
    0x085e9d38: 'king-kai-planet',
    0x085e9d44: 'kami-lookout',
    0x085e9d50: 'goku-in-ship',
    0x085e9d5c: 'planet-from-space',
    0x085e9d68: 'landed-ship',
    0x085e9d74: 'friends-reunited',
    0x085e9d80: 'goku-on-nimbus',
    0x085e9d8c: 'game-over',
    0x085e9d98: 'healing-pod',
    0x085e9da4: 'flying-over-snake-way',
    0x085e9db0: 'fallen-goku',
    0x085e9dbc: 'vegeta-attacks',
    0x085e9dc8: 'goku-vs-great-ape',
    0x081c678c: 'title-screen',
    0x081de578: 'main-menu',
    0x080102fc: 'publisher-logo',
    0x08010308: 'studio-logo',
    0x081f42c0: 'copyright',
    0x086d878c: 'title-english',
    0x086de02c: 'title-french',
    0x086e25f0: 'title-german',
    0x086e6bec: 'title-italian',
    0x086eb1b0: 'title-spanish',
    0x0815b340: 'text-font',
    0x085ea904: 'map-font',
}
OTHERS = [0x081c678c, 0x081de578]

BITMAPS = [0x080102fc, 0x08010308, 0x081f42c0,
           0x086d878c, 0x086de02c, 0x086e25f0, 0x086e6bec, 0x086eb1b0]

FONTS = [0x0815b340, 0x085ea904]
GRAPHICS = [TABLE + 12 * n for n in range(15)] + OTHERS + BITMAPS + FONTS

def huffman(rom, o):
    head = struct.unpack_from('<I', rom, o)[0]
    bits, size = head & 15, head >> 8
    tree = o + 4
    pos = tree + (rom[tree] + 1) * 2
    node, out, acc, filled = tree + 1, bytearray(), 0, 0
    while len(out) < size:
        word = struct.unpack_from('<I', rom, pos)[0]
        pos += 4
        for b in range(31, -1, -1):
            bit = word >> b & 1
            n = rom[node]
            child = (node & ~1) + (n & 0x3f) * 2 + 2 + bit
            if n >> (7 - bit) & 1:
                acc |= rom[child] << filled
                filled += bits
                if filled == 32:
                    out += struct.pack('<I', acc)
                    acc = filled = 0
                    if len(out) >= size: break
                node = tree + 1
            else:
                node = child
    return bytes(out[:size])

def lz77(d):
    size, out, i = struct.unpack_from('<I', d)[0] >> 8, bytearray(), 4
    while len(out) < size:
        flags = d[i]; i += 1
        for k in range(8):
            if len(out) >= size: break
            if flags & 0x80 >> k:
                n, disp = (d[i] >> 4) + 3, ((d[i] & 15) << 8 | d[i + 1]) + 1
                i += 2
                for _ in range(n): out.append(out[-disp])
            else:
                out.append(d[i]); i += 1
    return bytes(out)

def rle(d):
    size, out, i = struct.unpack_from('<I', d)[0] >> 8, bytearray(), 4
    while len(out) < size:
        f = d[i]; i += 1
        if f & 0x80:
            out += bytes([d[i]]) * ((f & 0x7f) + 3); i += 1
        else:
            out += d[i:i + (f & 0x7f) + 1]; i += (f & 0x7f) + 1
    return bytes(out[:size])

def unfilter(d, width):
    size = struct.unpack_from('<I', d)[0] >> 8
    out, prev = bytearray(), 0
    for i in range(4, 4 + size, width):
        prev = (prev + int.from_bytes(d[i:i + width], 'little')) & ((1 << 8 * width) - 1)
        out += prev.to_bytes(width, 'little')
    return bytes(out[:size])

def unpack(rom, address, flags):
    o = address - 0x08000000
    d = huffman(rom, o) if flags & 16 else rom[o:]
    if flags & 8: d = lz77(d)
    if flags & 4: d = rle(d)
    if flags & 2: d = unfilter(d, 2)
    if flags & 1: d = unfilter(d, 1)
    return d

def picture(rom, g):

    return struct.unpack_from('<III', rom, g - 0x08000000)

def shape(g):

    return (160, 120, 16) if g in FONTS else (240, 160, 256)

def decode(g, raw):

    w, h, _ = shape(g)
    assert len(raw) == (w * h if g not in FONTS else w * h // 2), (hex(g), len(raw))
    if g in FONTS:
        out = []
        for y in range(h):
            for x in range(w):
                b = raw[((y >> 3) * 20 + (x >> 3)) * 32 + (y & 7) * 4 + (x >> 1 & 3)]
                out.append(b >> 4 if x & 1 else b & 15)
        return out
    index = placement(g)
    return [raw[index(x, y)] for y in range(h) for x in range(w)]

def encode(g, indices):

    w, h, _ = shape(g)
    if g in FONTS:
        raw = bytearray(w * h // 2)
        for k, i in enumerate(indices):
            x, y = k % w, k // w
            raw[((y >> 3) * 20 + (x >> 3)) * 32 + (y & 7) * 4 + (x >> 1 & 3)] |= i << 4 if x & 1 else i
        return bytes(raw)
    raw = bytearray(w * h)
    index = placement(g)
    for k, i in enumerate(indices):
        raw[index(k % w, k // w)] = i
    return bytes(raw)

def png(raw, w=240, h=160):
    def chunk(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))

def to8(c):
    return (c & 31) * 255 // 31, (c >> 5 & 31) * 255 // 31, (c >> 10 & 31) * 255 // 31

def to555(rgb):
    r, g, b = (round(v * 31 / 255) for v in rgb[:3])
    return r | g << 5 | b << 10

assert all(to555(to8(c)) == c for c in range(0x8000))

def fingerprint(colors):

    import hashlib
    return hashlib.sha1(struct.pack(f'<{len(colors)}H', *colors)).hexdigest()

def tile_index(x, y):
    return (y >> 3) * 30 * 64 + (x >> 3) * 64 + (y & 7) * 8 + (x & 7)

def line_index(x, y):
    return 240 * y + x

def placement(g):

    return line_index if g in BITMAPS else tile_index

def original(rom, g):

    palette, data, flags = struct.unpack_from('<III', rom, g - 0x08000000)
    n = shape(g)[2]

    colors = [c & 0x7fff for c in struct.unpack_from(f'<{n}H', rom, palette - 0x08000000)]
    return decode(g, unpack(rom, data, flags)), colors, flags

def read_png(path, g=None):

    from PIL import Image
    w, h, most = shape(g)
    im = Image.open(path)
    if im.size != (w, h):
        sys.exit(f'{path} : {im.width} × {im.height} instead of {w} × {h}')
    if im.mode == 'P':
        flat = im.getpalette() or []
        palette = [to555(flat[i:i + 3]) for i in range(0, len(flat), 3)]
        indices = list(im.get_flattened_data())
        if max(indices) >= most:
            sys.exit(f'{path} : index {max(indices)}, {most} colors maximum')
        return indices, (palette + [0] * most)[:most]
    pixels = [to555(c) for c in im.convert('RGB').get_flattened_data()]
    palette = list(dict.fromkeys(pixels))
    if len(palette) > most:
        sys.exit(f'{path} : {len(palette)} colors (5 bits per channel), {most} maximum')
    index = {c: i for i, c in enumerate(palette)}
    return [index[c] for c in pixels], palette + [0] * (most - len(palette))

def lz77_encode(data):

    out = bytearray(struct.pack('<I', 0x10 | len(data) << 8))
    heads, i = {}, 0
    while i < len(data):
        flag_at, flags = len(out), 0
        out.append(0)
        for k in range(8):
            if i >= len(data):
                break
            best, where = 0, 0
            for j in reversed(heads.get(data[i:i + 3], [])[-64:]):
                if i - j > 4096:
                    break
                n = 0
                while n < 18 and i + n < len(data) and data[j + n] == data[i + n]:
                    n += 1
                if n > best:
                    best, where = n, j
                    if n == 18:
                        break
            step = best if best >= 3 else 1
            if best >= 3:
                d = i - where - 1
                flags |= 0x80 >> k
                out += bytes([(best - 3) << 4 | d >> 8, d & 255])
            else:
                out.append(data[i])
            for q in range(i, i + step):
                heads.setdefault(data[q:q + 3], []).append(q)
            i += step
        out[flag_at] = flags
    return bytes(out)

def build():
    root = ROOT / 'build/images'
    root.mkdir(parents=True, exist_ok=True)
    with (ROOT / 'data/images/originaux.csv').open(newline='') as f:
        rows = list(csv.DictReader(f))
    ld, changed = ['/* Compression of images (tools/images.py --build). */'], 0
    for r in rows:
        n = int(r['number'])
        g = GRAPHICS[n]
        indices, palette = read_png(OUT / r['file'], g)
        colors = [palette[i] for i in indices]
        if fingerprint(colors) == r['fingerprint']:
            for ext in ('bin', 'pal'):
                (root / f'{n:02d}.{ext}').write_bytes((ROOT / f'data/images/compressed/{n:02d}.{ext}').read_bytes())
            flags = int(r['compression'])
        else:
            (root / f'{n:02d}.bin').write_bytes(lz77_encode(encode(g, indices)))
            (root / f'{n:02d}.pal').write_bytes(struct.pack(f'<{len(palette)}H', *palette))
            flags, changed = 8, changed + 1
        ld.append(f'image_{n:02d}_compression = {flags};')
    (ROOT / 'build/images.ld').write_text('\n'.join(ld) + '\n')
    print(f'{len(rows)} images, {changed} modified'
          + (' : use make FLEXIBLE=1 if data no longer fits' if changed else ''))

def main():
    if '--build' in sys.argv:
        return build()
    rom = ROM.read_bytes()
    rows, origins = [], []
    for n, g in enumerate(GRAPHICS):
        palette, data, flags = picture(rom, g)
        name = f'{n:02d}-{NAMES.get(g, "image")}.png'
        rows.append([name, f'{g:08x}', f'{palette:08x}', f'{data:08x}', flags])
        indices, colors, _ = original(rom, g)
        origins.append([n, name, flags, fingerprint([colors[i] for i in indices])])
        if '--check' not in sys.argv:
            from PIL import Image
            OUT.mkdir(parents=True, exist_ok=True)
            im = Image.new('P', shape(g)[:2])
            im.putpalette([v for c in colors for v in to8(c)])
            im.putdata(indices)
            im.save(OUT / name, optimize=True)
    if '--check' in sys.argv:
        print(f'images.py : {len(rows)} images decoded')
        return
    with (OUT / 'index.csv').open('w', encoding='utf-8', newline='') as f:
        w = csv.writer(f)
        w.writerow(['file', 'descriptor', 'palette', 'data', 'compression'])
        w.writerows(rows)
    (ROOT / 'data/images').mkdir(parents=True, exist_ok=True)
    with (ROOT / 'data/images/originaux.csv').open('w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['number', 'file', 'compression', 'fingerprint'])
        w.writerows(origins)
    print(f'assets/images : {len(rows)} images')

if __name__ == '__main__':
    main()
