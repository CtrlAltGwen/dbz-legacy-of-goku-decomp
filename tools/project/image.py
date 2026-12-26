import csv
import re
import sys
from pathlib import Path
from struct import unpack_from
from relocations import routines, scan
from pointers import BASE, DATA, END, pointers

CART = 'reference/eu.gba'
OUT = Path('data/rom')
HEADER = 0xc0
SEGMENTS = [('game_data', DATA, END)]
CATALOGUES = ('src/rom.ld', 'data/maps/rom.ld')

def catalogue():

    out = {}
    for path in CATALOGUES:
        for name, value in re.findall(r'(rom_[0-9a-f]{8}) = 0x([0-9a-f]{8});', Path(path).read_text()):
            out[name] = int(value, 16)
    return out

def segment(address):

    for name, start, end in SEGMENTS:
        if start <= address <= end:
            return name, address - start
    raise ValueError(hex(address))

def string_symbols():

    return sorted(((n, a) for n, a in catalogue().items()
                   if a < DATA and not 0x0800f370 <= a < 0x0800f7cc), key=lambda x: x[1])

def strings(rom=None):

    rom = rom or Path(CART).read_bytes()
    return [(n, a, rom.index(b'\0', a - BASE) + 1 - (a - BASE)) for n, a in string_symbols()]

def asciz(data):
    text = ''.join(chr(b) if 32 <= b < 127 and chr(b) not in '"\\' else f'\\{b:03o}' for b in data)
    return f'.asciz "{text}"'

def sections(delta=0, free=False):

    options = ['.header=0x08000000', '.added_strings=0x087e5000']
    if not free:
        options += [f'.game_data=0x{DATA + delta:08x}']
    options += [f'.area_code.{name}=0x{address:08x}' for name, address in string_symbols()]
    return ('-Wl,-T,tools/flexible.ld ' if free else '') + '-Wl,' + ','.join('--section-start=' + o for o in options)

VIDEOS = [(0x081f6818, 'video_goku_super_saiyan', 'data/videos/goku-super-saiyan.flc'),
          (0x083638dc, 'video_shenron_and_logo', 'data/videos/shenron-and-logo.flc'),
          (0x0850b580, 'video_shenron', 'data/videos/shenron.flc')]

def pictures(rom):

    import images
    from trace_data import huffman_end, lz77_end, rle_end
    out = []
    for n, g in enumerate(images.GRAPHICS):
        palette, data, flags = unpack_from('<III', rom, g - BASE)
        first = 16 if flags & 16 else 8 if flags & 8 else 4
        end = BASE + {16: huffman_end, 8: lz77_end, 4: rle_end}[first](data - BASE)

        assert palette - 4 < end <= palette, hex(g)
        end = palette
        out.append((n, g, data, end, palette))
    return out

def resources(rom):

    out = []
    for address, label, path in VIDEOS:
        size, magic = unpack_from('<IH', rom, address - BASE)
        assert magic == 0xaf11, hex(address)
        out.append((address, address + size, label, path, path))
    import images
    for n, g, data, end, palette in pictures(rom):
        out.append((data, end, f'image_{n:02d}_data', f'build/images/{n:02d}.bin',
                    f'data/images/compressed/{n:02d}.bin'))
        out.append((palette, palette + 2 * images.shape(g)[2], f'image_{n:02d}_palette', f'build/images/{n:02d}.pal',
                    f'data/images/compressed/{n:02d}.pal'))

    import icons
    out += [(a, b, label, path, None) for a, b, label, path in icons.resources(rom)]

    import portraits
    for d, palette, data, end, _, _ in portraits.portraits(rom):
        out.append((data, end, f'portrait_{d:08x}_data', f'build/portraits/{d:08x}.bin', None))
        out.append((palette, palette + 32, f'portrait_{d:08x}_palette', f'build/portraits/{d:08x}.pal', None))

    import sprites_png
    for a, (size, *_) in sprites_png.blocks(rom).items():
        out.append((a, a + size, f'sprite_{a:08x}', f'build/sprites/{a:08x}.bin', None))

    import maps_png
    for r in maps_png.objects(rom):
        a = int(r['address'], 16)
        out.append((a, a + r['bytes'], f'{r["kind"]}_{a:08x}', f'build/maps/{a:08x}.bin', None))
    return out

def boundaries_of(rom):

    out = [(start, seg) for seg, start, _ in SEGMENTS]
    for start, end, label, _, _ in resources(rom):
        out += [(start, label), (end, f'block_{end:08x}')]

    import characters
    import engine
    import scenes
    import quests
    import maps
    import conversations
    import icons
    import fighters
    import music
    names = {n for _, n in out}
    for start, (size, label, _) in {**characters.objects(rom), **engine.objects(rom),
                                    **scenes.objects(rom), **quests.objects(rom),
                                    **maps.placed(), **conversations.objects(rom),
                                    **icons.objects(rom), **fighters.objects(rom),
                                    **music.objects(rom)}.items():
        out.append((start, label))
        if f'block_{start + size:08x}' not in names:
            out.append((start + size, f'block_{start + size:08x}'))
            names.add(f'block_{start + size:08x}')
    return sorted(out)

def boundaries():

    return sorted((int(a, 16), n) for n, a in
                  re.findall(r'^(\w+):  @ boundary ([0-9A-F]{8})$', (OUT / 'image.s').read_text(), re.M))

RESTS = {
    0x08011df0: 'Map probe and empty map screen',
    0x080122a2: 'Intro message window',
    0x080122c8: 'Language names and runtime messages',
    0x08010500: 'Sprite viewer and HUD origin',
    0x08010860: 'Sprite viewer names',
}

def asm_string(raw):

    out = ''
    for c in raw:
        ch = chr(c)
        out += ('\\' + ch if ch in '"\\' else ch) if 32 <= c < 127 else f'\\{c:03o}'
    return out

def rest_source(rom, a, b):

    out = []
    for start, text in RESTS.items():
        if a <= start - BASE < b:
            out.append(f'    @ {start:08X} : {text}')
    i = a
    while i < b:
        zeros = i
        while zeros < b and rom[zeros] == 0:
            zeros += 1
        if zeros - i >= 8:
            out.append(f'    .fill {zeros - i}, 1, 0  @ {BASE + i:08X}')
            i = zeros
            continue
        end = i
        while end < b and (32 <= rom[end] < 127 or rom[end] >= 0x80):
            end += 1
        if end - i >= 4 and end < b and rom[end] == 0 and any(65 <= c < 123 for c in rom[i:end]):
            out.append(f'    .asciz "{asm_string(rom[i:end])}"  @ {BASE + i:08X}')
            i = end + 1
            continue
        stop = i + 1
        while stop < b and stop - i < 16:
            if rom[stop] == 0 and stop + 8 <= b and not any(rom[stop:stop + 8]):
                break
            if 32 <= rom[stop] < 127 and stop + 4 < b and all(32 <= c < 127 for c in rom[stop:stop + 4]):
                break
            stop += 1
        out.append('    .byte ' + ', '.join(f'0x{c:02x}' for c in rom[i:stop]) + f'  @ {BASE + i:08X}')
        i = stop
    return out

def header(rom):

    h = rom[:HEADER]
    title, code, maker = h[0xa0:0xac], h[0xac:0xb0], h[0xb0:0xb2]
    import header
    assert header.checksum(h) == h[0xbd]
    assert h[0xb2] == 0x96 and not any(h[0xb5:0xbc]) and not any(h[0xbe:0xc0])
    out = ['    .word 0x%08x  @ branch to 080000C0' % unpack_from('<I', h)[0],
           '    @ BIOS logo, 156 bytes']
    out += ['    .byte ' + ', '.join(f'0x{b:02x}' for b in h[i:i + 12]) for i in range(4, 0xa0, 12)]
    out += [f'    .ascii "{asm_string(title.rstrip(bytes(1)))}"', f'    .fill {12 - len(title.rstrip(bytes(1)))}, 1, 0  @ title',
            f'    .ascii "{code.decode()}"  @ game code',
            f'    .ascii "{maker.decode()}"  @ publisher',
            '    .byte 0x96, %d, %d  @ fixed byte, unit, device' % (h[0xb3], h[0xb4]),
            '    .fill 7, 1, 0',
            '    .byte %d  @ version' % h[0xbc],
            '    .byte 0  @ checksum calculated by tools/header.py',
            '    .hword 0']
    return out

def relative(address, limits):

    if address == END:
        address -= 1
        start, name = max(l for l in limits if l[0] <= address)
        return f'{name} + {address + 1 - start:#x}'
    start, name = max(l for l in limits if l[0] <= address)
    return f'{name} + {address - start:#x}'

TEXTS = Path('data/strings')

def text_cases(rom):

    import inject
    out = {}
    for name, (_, rows) in inject.slots(rom).items():
        for row, places in enumerate(rows):
            for lang in range(5):
                for slot in places[lang] if isinstance(places[lang], list) else [places[lang]]:
                    out[slot] = (name, row, lang)
    return out

def generate():
    rom = Path(CART).read_bytes()
    names = routines()
    kept, unknown = scan(rom, names)
    res = resources(rom)
    limits = boundaries_of(rom)
    import characters
    import engine
    every = {o: names[t] for o, t in kept if DATA - BASE <= o < END - BASE}
    for o in pointers(rom):
        if o >= DATA - BASE:
            assert o not in every, hex(BASE + o)
            every[o] = relative(unpack_from('<I', rom, o)[0], limits)
    people = characters.generate(rom, lambda a: relative(a, limits))
    people.update(engine.generate(rom, lambda a: every.get(a - BASE)))
    import scenes
    people.update(scenes.generate(rom, lambda a: relative(a, limits)))
    import quests
    people.update(quests.generate(rom, lambda a: relative(a, limits)))

    import maps
    people.update(maps.placed())

    import conversations
    people.update(conversations.generate(rom, lambda a: relative(a, limits), set(text_cases(rom))))
    import icons
    people.update(icons.generate(rom, lambda a: relative(a, limits)))
    import fighters
    people.update(fighters.generate(rom, lambda a: relative(a, limits)))
    import music
    people.update(music.generate(rom))
    spans = sorted([(s, e) for s, e, *_ in res] + [(a, a + n) for a, (n, _, _) in people.items()])
    for (_, e), (s, _) in zip(spans, spans[1:]):
        assert e <= s, f'overlap at {s:08x}'
    inside = lambda o: any(s <= BASE + o < e for s, e in spans)
    words = {o: ('.word ' + names[t], f'routine {t | 1:08X}')
             for o, t in kept if DATA - BASE <= o < END - BASE and not inside(o)}
    data_pointers = [o for o in pointers(rom) if o >= DATA - BASE and not inside(o)]
    for o in data_pointers:
        value = unpack_from('<I', rom, o)[0]
        words[o] = ('.word ' + relative(value, limits), f'{value:08X}')

    for n, g, *_ in pictures(rom):
        flags = unpack_from('<I', rom, g + 8 - BASE)[0]
        words[g + 8 - BASE] = (f'.word image_{n:02d}_compression', f'compression {flags}')

    import portraits
    for d, *_ in portraits.portraits(rom):
        flags = unpack_from('<I', rom, d + 8 - BASE)[0]
        words[d + 8 - BASE] = (f'.word portrait_{d:08x}_compression', f'compression {flags}')

    cases = text_cases(rom)
    chains = {}
    for slot in cases:
        address = unpack_from('<I', rom, slot - BASE)[0]
        if inside(slot - BASE):
            assert slot - BASE not in data_pointers, hex(slot)
        else:
            assert slot - BASE in data_pointers, hex(slot)
            words[slot - BASE] = (f'.word t_{slot:08x}', f'text {address:08X}')
        chains[address] = rom.index(b'\0', address - BASE) + 1 - (address - BASE)
    for a, size in chains.items():
        assert not any(a - BASE <= w < a - BASE + size for w in words), hex(a)
    out = ['@ Cartridge image extracted by tools/image.py.',
           '    .include "build/strings.s"  @ CSV strings (tools/strings.py)',
           '    .include "data/characters/characters.s"  @ sprite definitions (tools/characters.py)',
           '    .include "data/engine/tables.s"  @ engine tables (tools/engine.py)',
           '    .include "data/scenes/scenes.s"  @ scene scripts (tools/scenes.py)',
           '    .include "data/quests/quests.s"  @ quests (tools/quests.py)',
           '    .include "data/conversations/conversations.s"  @ conversations (tools/conversations.py)',
           '    .include "data/icons/icons.s"  @ icon headers (tools/icons.py)',
           '    .include "data/fighters/fighters.s"  @ combat records (tools/fighters.py)',
           '    .include "build/music/music.s"  @ music, built by tools/music.py --build',
           '    .include "data/maps/macros.inc"  @ maps (tools/maps.py)',
           *[f'    .include "data/maps/map_{i:02d}.s"' for i in range(42)],
           '    .include "data/maps/table.s"',

           '    .section .header,"a"',
           *header(rom),
           '    .word 0xe51ff004  @ 080000C0 : ldr pc, [pc, #-4], jump to rebuilt reset handler',
           '    .word reset', '']
    for name, address, size in strings(rom):
        out += [f'    .section .area_code.{name},"a"', f'    .global {name}', f'{name}:',
                '    ' + asciz(rom[address - BASE:address - BASE + size - 1]), '']
    def raw(a, b):

        if b > a:
            out.extend(rest_source(rom, a, b))

    def label(address, name):
        out.extend([f'    .global {name}', f'{name}:  @ boundary {address:08X}'])

    for seg, start, end in SEGMENTS:
        out.append(f'    .section .{seg},"a"')
        label(start, seg)
        events = sorted([(o, 'word') for o in words if start - BASE <= o < end - BASE]
                        + [(s - BASE, r) for r in res for s in [r[0]] if start <= s < end]
                        + [(a - BASE, 'text') for a in chains if start <= a < end]
                        + [(a - BASE, ('character', a)) for a in people if start <= a < end])
        position = start - BASE
        for o, what in events:
            raw(position, o)
            if what == 'word':
                word, comment = words[o]
                out.append(f'    {word}  @ {BASE + o:08X} : {comment}')
                position = o + 4
            elif what == 'text':
                out.append(f'    string_{BASE + o:08x}')
                position = o + chains[BASE + o]
            elif what[0] == 'character':
                a = what[1]
                size, name, _ = people[a]
                label(a, name)
                out.append(f'    object_{a:08x}')
                if (a + size, f'block_{a + size:08x}') in limits:
                    label(a + size, f'block_{a + size:08x}')
                position = o + size
            else:
                s, e, name, path, saved = what
                assert e <= end
                if saved:
                    Path(saved).parent.mkdir(parents=True, exist_ok=True)
                    Path(saved).write_bytes(rom[s - BASE:e - BASE])
                label(s, name)
                out.append(f'    .incbin "{path}"')

                out.append(f'    .fill ({(e - start) % 4} - (. - {seg})) & 3, 1, 0xff')
                label(e, f'block_{e:08x}')
                position = e - BASE
        raw(position, end - BASE)
        out.append('')
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / 'header.bin').unlink(missing_ok=True)
    (OUT / 'data.bin').unlink(missing_ok=True)
    (OUT / 'image.s').write_text('\n'.join(out) + '\n')
    TEXTS.mkdir(parents=True, exist_ok=True)
    with open(TEXTS / 'cases.csv', 'w', newline='') as f:
        rows = csv.writer(f)
        rows.writerow(['case', 'string', 'file', 'row', 'language'])
        for slot, (name, row, lang) in sorted(cases.items()):
            rows.writerow([f'{slot:08X}', f'{unpack_from("<I", rom, slot - BASE)[0]:08X}', name, row, lang])
    with open(TEXTS / 'strings.csv', 'w', newline='') as f:
        rows = csv.writer(f)
        rows.writerow(['string', 'bytes'])
        for a in sorted(chains):
            rows.writerow([f'{a:08X}', rom[a - BASE:a - BASE + chains[a] - 1].hex()])
    with open(OUT / 'relocations.csv', 'w', newline='') as f:
        rows = csv.writer(f)
        rows.writerow(['position', 'original', 'symbol'])
        for o, t in sorted(kept):

            if DATA - BASE <= o < END - BASE and not any(s <= BASE + o < e for s, e, *_ in res):
                rows.writerow([f'{BASE + o:08X}', f'{t | 1:08X}', names[t]])
    with open(OUT / 'relocations_unknown.csv', 'w', newline='') as f:
        rows = csv.writer(f)
        rows.writerow(['position', 'target'])
        for o, t in unknown:
            rows.writerow([f'{BASE + o:08X}', f'{t:08X}'])
    print(f'{sum(c.startswith("routine") for _, c in words.values())} routine pointers and {len(data_pointers)} symbolic pointers '
          f'to data, {len(res)} resource files, {len(chains)} strings')

def linker_symbols():

    strings_ = {n for n, _ in string_symbols()}
    limits = boundaries()
    out = ['/* Symbols rom_ (tools/image.py --symbols). Generated file. */']
    for name, address in sorted(catalogue().items(), key=lambda x: x[1]):
        if name in strings_:
            continue
        if DATA <= address <= END:
            out.append(f'{name} = {relative(address, limits)};')
        else:
            out.append(f'{name} = 0x{address:08x};')
    return '\n'.join(out) + '\n'

if __name__ == '__main__':
    if '--symbols' in sys.argv:
        print(linker_symbols(), end='')
    elif '--sections' in sys.argv:
        rest = sys.argv[sys.argv.index('--sections') + 1:]
        if rest == ['--flexible']:
            print(sections(free=True))
        else:
            print(sections(int(rest[0], 0) if rest else 0))
    else:
        generate()
