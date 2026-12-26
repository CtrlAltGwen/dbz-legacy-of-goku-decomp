import csv, struct, sys
from pathlib import Path

ROOT = Path(__file__).parent.parent
FLIC = ROOT / 'data/videos'
OUT = ROOT / 'assets/videos'
VIDEOS = [
    (0x081f6818, 'goku-super-saiyan'),
    (0x083638dc, 'shenron-and-logo'),
    (0x0850b580, 'shenron'),
]

def s8(b): return b - 256 if b > 127 else b

def frames(rom, address):

    o = address - 0x08000000
    magic, count, w, h = struct.unpack_from('<HHHH', rom, o + 4)
    speed = struct.unpack_from('<H', rom, o + 16)[0]
    assert magic in (0xaf11, 0xaf12), hex(address)
    delay = round((speed or 1) * 100 / 70) if magic == 0xaf11 else max(1, round(speed / 10))
    pix, pal, out = bytearray(w * h), bytearray(768), []
    o += 128
    for _ in range(count):
        size, kind = struct.unpack_from('<IH', rom, o)
        if kind == 0xf100:
            o += size
            size, kind = struct.unpack_from('<IH', rom, o)
        if kind == 0xf1fa:
            chunks, c = struct.unpack_from('<H', rom, o + 6)[0], o + 16
            for _ in range(chunks):
                csize, ctype = struct.unpack_from('<IH', rom, c)
                d = c + 6
                if ctype in (4, 11):
                    shift = 0 if ctype == 4 else 2
                    p, index = d + 2, 0
                    for _ in range(struct.unpack_from('<H', rom, d)[0]):
                        index += rom[p]; n = rom[p + 1] or 256; p += 2
                        for k in range(3 * n):
                            pal[3 * index + k] = rom[p + k] << shift & 255
                        p += 3 * n; index += n
                elif ctype == 7:
                    p, line = d + 2, 0
                    for _ in range(struct.unpack_from('<H', rom, d)[0]):
                        word = struct.unpack_from('<h', rom, p)[0]; p += 2
                        while word & 0xc000:
                            if word & 0xc000 == 0xc000: line -= w * word
                            elif word < 0: pix[line + w - 1] = word & 255
                            word = struct.unpack_from('<h', rom, p)[0]; p += 2
                        x = line
                        for _ in range(word):
                            x += rom[p]; n = s8(rom[p + 1]); p += 2
                            if n >= 0: pix[x:x + 2 * n] = rom[p:p + 2 * n]; p += 2 * n; x += 2 * n
                            else: pix[x:x - 2 * n] = rom[p:p + 2] * -n; p += 2; x -= 2 * n
                        line += w
                elif ctype == 12:
                    skip, lines = struct.unpack_from('<HH', rom, d)
                    p = d + 4
                    for y in range(skip, skip + lines):
                        x = y * w
                        packets = rom[p]; p += 1
                        for _ in range(packets):
                            x += rom[p]; n = s8(rom[p + 1]); p += 2
                            if n >= 0: pix[x:x + n] = rom[p:p + n]; p += n; x += n
                            else: pix[x:x - n] = bytes([rom[p]]) * -n; p += 1; x -= n
                elif ctype == 13:
                    pix[:] = bytes(w * h)
                elif ctype == 15:
                    p, x = d, 0
                    for _ in range(h):
                        packets = rom[p]; p += 1
                        for _ in range(packets):
                            n = s8(rom[p]); p += 1
                            if n < 0: pix[x:x - n] = rom[p:p - n]; p -= n; x -= n
                            else: pix[x:x + n] = bytes([rom[p]]) * n; p += 1; x += n
                elif ctype == 16:
                    pix[:] = rom[d:d + w * h]
                c += csize
        out.append((bytes(pix), bytes(pal)))
        o += size
    return w, h, delay, out

def lzw(data):

    clear, end = 256, 257
    out, acc, bits = bytearray(), 0, 0
    def emit(code, width):
        nonlocal acc, bits
        acc |= code << bits; bits += width
        while bits >= 8:
            out.append(acc & 255); acc >>= 8; bits -= 8
    table, width, prefix = {}, 9, None
    emit(clear, width)
    for b in data:
        if prefix is None: prefix = b; continue
        key = (prefix, b)
        if key in table: prefix = table[key]; continue
        emit(prefix, width)
        code = 258 + len(table)
        if code < 4096:
            table[key] = code
            if code == 1 << width and width < 12: width += 1
        else:
            emit(clear, width); table, width = {}, 9
        prefix = b
    emit(prefix, width)
    emit(end, width)
    if bits: out.append(acc & 255)
    return bytes(out)

def gif(w, h, delay, images):
    out = bytearray(b'GIF89a' + struct.pack('<HHBBB', w, h, 0, 0, 0))
    out += b'\x21\xff\x0bNETSCAPE2.0\x03\x01\x00\x00\x00'
    for pix, pal in images:
        out += b'\x21\xf9\x04\x00' + struct.pack('<H', delay) + b'\x00\x00'

        out += b'\x2c' + struct.pack('<HHHHB', 0, 0, w, h, 0x87)
        out += bytes(v & 0xf8 | v >> 5 for v in pal)
        data = lzw(pix)
        out += b'\x08'
        for i in range(0, len(data), 255):
            out += bytes([len(data[i:i + 255])]) + data[i:i + 255]
        out += b'\x00'
    return bytes(out + b'\x3b')

def main():
    rows = []
    for address, name in VIDEOS:
        w, h, delay, images = frames((FLIC / f'{name}.flc').read_bytes(), 0x08000000)
        rows.append([f'{name}.gif', f'{address:08x}', w, h, len(images), delay * 10])
        if '--check' not in sys.argv:
            OUT.mkdir(parents=True, exist_ok=True)
            (OUT / f'{name}.gif').write_bytes(gif(w, h, delay, images))
    if '--check' in sys.argv:
        print(f'videos.py : {len(rows)} animations, {sum(r[4] for r in rows)} images decoded')
        return
    with (OUT / 'index.csv').open('w', encoding='utf-8', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['file', 'address', 'width', 'height', 'images', 'ms per frame'])
        writer.writerows(rows)
    print(f'assets/videos : {len(rows)} animations')

if __name__ == '__main__':
    main()
