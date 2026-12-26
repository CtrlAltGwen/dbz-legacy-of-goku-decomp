import csv
import re
import subprocess
import sys
from pathlib import Path
from struct import unpack_from

BASE = 0x08000000
TABLE = 0x081f674c
COUNT = 42
OUT = Path('data/maps')
rom = Path('reference/eu.gba').read_bytes()
assert rom[172:176] == b'ALGP'
with open('tools/routines.csv') as f:
    ROUTINES = {int(r['address'], 16): r['symbol'] for r in csv.DictReader(f)}
EXIT, HEALTH = 0x08003610, 0x080043f0
AREA_SIZE = {EXIT: 20, HEALTH: 20, 0x08006374: 16, 0x08006394: 16}

def w(a):
    return unpack_from('<I', rom, a - BASE)[0]

def s16(a):
    return unpack_from('<h', rom, a - BASE)[0]

def u16(a):
    return unpack_from('<H', rom, a - BASE)[0]

def b(a):
    return rom[a - BASE]

class Obj:
    def __init__(self, address, size, label, map_id, comment=''):
        self.address, self.size, self.label, self.map = address, size, label, map_id
        self.comment, self.lines = comment, []

    @property
    def align(self):
        return 4 if not self.address & 3 else (2 if not self.address & 1 else 1)

objects = {}
blobs = set()

def blob(address, size_hint=''):
    if not address:
        return '0'
    name = f'rom_{address:08x}'
    blobs.add(name)
    return name

def new(address, size, label, map_id, comment=''):
    if address in objects:
        assert objects[address].size == size, (hex(address), label)
        return objects[address], False
    o = Obj(address, size, label, map_id, comment)
    objects[address] = o
    return o, True

def code(value):
    assert value & 1 and value - 1 in ROUTINES, hex(value)
    return ROUTINES[value - 1]

def describe(i):
    d = w(TABLE + 4 * i)
    p = f'map_{i:02}'
    o, _ = new(d, 52, p, i, 'descriptor')
    sx, sy, tx, ty = (s16(d + k) for k in (0, 2, 4, 6))
    screens = sx * sy
    extras, banks, gfx = w(d + 20), w(d + 24), w(d + 28)
    layers = [w(d + 32 + 4 * k) for k in range(3)]
    palette, common = w(d + 44), w(d + 48)
    L = o.lines
    L.append(f'    .hword {sx}, {sy}  @ screens of 30 × 20 tiles')
    L.append(f'    .hword {tx}, {ty}  @ tiles')
    L.append('    .word ' + ', '.join(blob(w(d + 8 + 4 * k)) for k in range(3))
             + '  @ collisions : walk, flight, beam')
    L.append(f'    .word {p + "_extras" if extras else "0"}')
    L.append(f'    .word {p}_banks')
    L.append(f'    .word {p + "_graphics" if gfx else "0"}')
    L.append('    .word ' + ', '.join(f'{p}_layer_{k}' if layers[k] else '0' for k in range(3)))
    L.append(f'    .word {blob(palette)}  @ palette')
    L.append(f'    .word {p + "_shared" if common else "0"}  @ shared resource')
    if extras:
        describe_extras(extras, p, i)

    bk, _ = new(banks, screens, f'{p}_banks', i, 'graphics bank per screen (0 : shared)')
    values = list(rom[banks - BASE:banks - BASE + screens])
    for k in range(0, screens, sx):
        bk.lines.append('    .byte ' + ', '.join(map(str, values[k:k + sx])))

    if gfx:
        n = max(values)
        g, _ = new(gfx, 4 * n, f'{p}_graphics', i, 'compressed graphics per bank')
        for k in range(n):
            rec = w(gfx + 4 * k)
            g.lines.append(f'    .word {p + "_graphic_" + str(k + 1) if rec else "0"}')
            if rec:
                packed(rec, f'{p}_graphic_{k + 1}', i)
    if common:
        packed(common, f'{p}_shared', i)
    for k, table in enumerate(layers):
        if table:
            t, _ = new(table, 4 * screens, f'{p}_layer_{k}', i, f'layer {k} per screen')
            for s in range(screens):
                t.lines.append(f'    .word {blob(w(table + 4 * s))}')

def packed(address, label, i):
    o, fresh = new(address, 8, label, i, 'resource: data, compression (16 Huffman, 8 LZ77, 4 RLE, 2/1 filters)')
    if fresh:

        o.lines.append(f'    .word {blob(w(address))}, tiles_{w(address):08x}_compression'
                       f'  @ original {w(address + 4):#x}')

def describe_extras(e, p, i):
    o, _ = new(e, 44, f'{p}_extras', i, 'Extras')
    L = o.lines
    L.append(f'    .byte {b(e)}, {b(e + 1)}  @ music, speed')
    L.append(f'    .hword {u16(e + 2)}, {u16(e + 4)}  @ first animated tile, count')
    L.append(f'    .byte {b(e + 6)}, {b(e + 7)}')
    kinds = (('actors', 12, actors), ('objects', 8, pickups), ('areas', 4, areas),
             ('breakables', 8, breakables))
    for k, (name, size, fn) in enumerate(kinds):
        n, a = unpack_from('<iI', rom, e - BASE + 8 + 8 * k)
        L.append(f'    .word {n}, {p + "_" + name if a else "0"}')
        if a:
            fn(a, n, f'{p}_{name}', i)
    L.append(f'    .hword {s16(e + 40)}, {s16(e + 42)}  @ start position')

def actors(a, n, label, i):
    o, _ = new(a, 12 * n, label, i, 'actor x, y, id, condition, flag, type, message, variant')
    for k in range(n):
        r = a + 12 * k
        args = [s16(r), s16(r + 2), b(r + 4), b(r + 5), u16(r + 6), b(r + 8), b(r + 9), b(r + 10)]
        if b(r + 11):
            args.append(b(r + 11))
        o.lines.append('    actor ' + ', '.join(map(str, args)))

def pickups(a, n, label, i):
    o, _ = new(a, 8 * n, label, i, 'collectible x, y, value')
    for k in range(n):
        r = a + 8 * k
        o.lines.append(f'    collectible {s16(r)}, {s16(r + 2)}, {w(r + 4):#x}')

def breakables(a, n, label, i):
    o, _ = new(a, 8 * n, label, i, 'breakable image, ?, x, y')
    for k in range(n):
        r = a + 8 * k
        o.lines.append('    breakable ' + ', '.join(str(u16(r + 2 * j)) for j in range(4)))

def areas(a, n, label, i):
    o, _ = new(a, 4 * n, label, i, 'map areas')
    for k in range(n):
        z = w(a + 4 * k)
        routine = w(z) - 1
        zl = f'{label[:-1]}_{k + 1}'
        zo, fresh = new(z, AREA_SIZE[routine], zl, i, ROUTINES[routine])
        o.lines.append(f'    .word {zo.label}')
        if not fresh:
            continue
        box = ', '.join(str(s16(z + 4 + 2 * j)) for j in range(4))
        if routine == EXIT:
            zo.lines.append(f'    exit {box}, {b(z + 12)}, {b(z + 13)}, {u16(z + 14)}, '
                            f'{s16(z + 16)}, {s16(z + 18)}')
        elif routine == HEALTH:
            zo.lines.append(f'    area_health {box}, {b(z + 12)}, {b(z + 13)}, {b(z + 14)}, '
                            f'{b(z + 15)}, {unpack_from("<i", rom, z - BASE + 16)[0]}')
        else:
            zo.lines.append(f'    area {ROUTINES[routine]}, {box}, {b(z + 12)}, {b(z + 13)}, '
                            f'{b(z + 14)}, {b(z + 15)}')

MACROS = """@ Map macros (tools/maps.py).
.macro actor x, y, id, condition, flag, type, message, variant, remainder=0
    .hword \\x, \\y
    .byte \\id, \\condition
    .hword \\flag
    .byte \\type, \\message, \\variant, \\remainder
.endm
.macro collectible x, y, value
    .hword \\x, \\y
    .word \\value
.endm
.macro breakable image, unknown, x, y
    .hword \\image, \\unknown, \\x, \\y
.endm
@ Area: routine, rectangle, modes (1 walking, 2 flying), ID, argument.
.macro area routine, x1, y1, x2, y2, modes, id, arg, remainder=0
    .word \\routine
    .hword \\x1, \\y1, \\x2, \\y2
    .byte \\modes, \\id, \\arg, \\remainder
.endm
@ Exit : destination map and position in pixels.
.macro exit x1, y1, x2, y2, modes, id, map, x, y
    .word apply_area_data
    .hword \\x1, \\y1, \\x2, \\y2
    .byte \\modes, \\id
    .hword \\map, \\x, \\y
.endm
@ Heal (positive) or damage (negative) every 60 frames.
.macro area_health x1, y1, x2, y2, modes, id, arg, remainder, amount
    .word area_health_event
    .hword \\x1, \\y1, \\x2, \\y2
    .byte \\modes, \\id, \\arg, \\remainder
    .word \\amount
.endm
"""

def emit(o):

    return '\n'.join([f'.macro object_{o.address:08x}  @ {o.label} — {o.comment}'] + o.lines
                     + ['.endm']) + '\n'

def placed():

    if not objects:
        for i in range(COUNT):
            describe(i)
    out = {o.address: (o.size, o.label, 'map') for o in objects.values() if o.map is not None}
    out[TABLE] = (4 * COUNT, 'maps', 'table')
    return out

def generate():
    for i in range(COUNT):
        describe(i)
    check_layout()
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / 'macros.inc').write_text(MACROS)
    for i in range(COUNT):
        mine = [o for o in objects.values() if o.map == i]
        text = (f'@ Map {i:02} — generated by tools/maps.py.\n'
                '@ The linker places each block at its original address.\n'
                '@ data/rom/image.s defines the label. Macros : data/maps/macros.inc.\n\n'
                + '\n'.join(emit(o) for o in mine))
        (OUT / f'map_{i:02}.s').write_text(text)
    table, _ = new(TABLE, 4 * COUNT, 'maps', None, 'map table (src/maps.c)')
    table.lines = [f'    .word map_{i:02}' for i in range(COUNT)]
    (OUT / 'table.s').write_text('@ Map table — tools/maps.py.\n' + emit(table))
    known = set(Path('src/rom.ld').read_text().split())
    (OUT / 'rom.ld').write_text(
        '/* Raw map data (tools/maps.py). */\n'
        + ''.join(f'{n} = 0x{n[4:]};\n' for n in sorted(blobs) if n not in known))
    print(f'{COUNT} maps, {len(objects)} structures, {len(blobs)} raw resources')

def check_layout():

    spans = sorted((o.address, o.address + o.size, o.label) for o in objects.values())
    for (a, b_, la), (c, d, lc) in zip(spans, spans[1:]):
        assert b_ <= c, f'{la} overlaps {lc}'

def origins(symbols):

    if not objects:
        for i in range(COUNT):
            describe(i)
    out = [(symbols[o.label], symbols[o.label] + o.size, o.address)
           for o in objects.values() if o.label in symbols]
    if 'maps' in symbols:
        out.append((symbols['maps'], symbols['maps'] + 4 * COUNT, TABLE))
    return sorted(out)

def to_origin(value, spans):

    if isinstance(value, int):
        for a, b, origin in spans:
            if a <= value < b:
                return origin + value - a
    return value

def translate(value, spans):

    if isinstance(value, (bytes, bytearray)):
        return translate_memory(value, spans)
    if isinstance(value, (tuple, list)):
        return type(value)(translate(x, spans) for x in value)
    return to_origin(value, spans)

def translate_memory(memory, spans):
    import re
    from struct import pack
    if not spans:
        return memory
    low, high = spans[0][0], spans[-1][1]

    pattern = re.compile(b'(?s)(?=..[%s-%s]%s)' % (
        re.escape(bytes([low >> 16 & 255])), re.escape(bytes([(high - 1) >> 16 & 255])),
        re.escape(bytes([low >> 24]))))
    out = None
    for found in pattern.finditer(memory):
        o = found.start()
        if o & 3:
            continue
        value = unpack_from('<I', memory, o)[0]
        new_value = to_origin(value, spans)
        if new_value != value:
            out = out or bytearray(memory)
            out[o:o + 4] = pack('<I', new_value)
    return bytes(out) if out else memory

def sources():
    return sorted(OUT.glob('map_*.s')) + [OUT / 'table.s']

def check():

    build = Path('build/maps_check')
    build.mkdir(parents=True, exist_ok=True)
    found = []
    for src in sources():
        found += [(a, label) for a, label in
                  re.findall(r'^\.macro object_([0-9a-f]{8})  @ (\w+) ', src.read_text(), re.M)]

    text = ['    .include "data/maps/macros.inc"']
    text += [f'    .include "{src}"' for src in sources()]
    for a, label in found:
        text += [f'    .section .rodata.{label},"a"', f'    .global {label}', f'{label}:', f'    object_{a}']
    (build / 'maps.s').write_text('\n'.join(text) + '\n')
    obj = build / 'maps.o'
    subprocess.run(['arm-none-eabi-as', '-I', '.', str(build / 'maps.s'), '-o', str(obj)], check=True)
    sections = [(label, int(a, 16)) for a, label in found]
    script = ['SECTIONS {']
    script += [f'  .rodata.{l} 0x{a:08x} : {{ *(.rodata.{l}) }}' for l, a in sections]
    script.append('}')
    for a, name in ROUTINES.items():
        script.append(f'{name} = 0x{a + 1:08x};')
    for src in sources():
        for data, flags in re.findall(r'tiles_([0-9a-f]{8})_compression  @ original (0x[0-9a-f]+)', src.read_text()):
            script.append(f'tiles_{data}_compression = {flags};')
    script += [l for l in (OUT / 'rom.ld').read_text().splitlines() if l.startswith('rom_')]
    script += [l for l in Path('src/rom.ld').read_text().splitlines() if l.startswith('rom_')]
    (build / 'original.ld').write_text('\n'.join(script) + '\n')
    elf = build / 'maps.elf'
    subprocess.run(['arm-none-eabi-ld', '-T', str(build / 'original.ld'), str(obj), '-o', str(elf)],
                   check=True)
    bad = 0
    for label, address in sections:
        out = build / 'section.bin'
        subprocess.run(['arm-none-eabi-objcopy', '-O', 'binary', '--only-section',
                        f'.rodata.{label}', str(elf), str(out)], check=True)
        data = out.read_bytes()
        if data != rom[address - BASE:address - BASE + len(data)] or not data:
            bad += 1
            print(f'difference : {label} ({address:08X})')
    print(f'{len(sections)} structures compared with the cartridge, {bad} differences')
    return bad == 0

if __name__ == '__main__':
    if '--check' in sys.argv:
        sys.exit(0 if check() else 1)
    generate()
