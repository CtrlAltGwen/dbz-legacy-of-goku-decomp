import csv, re, sys
from pathlib import Path
from struct import unpack_from

ROM = Path(__file__).parent.parent / 'reference/eu.gba'
OUT = Path(__file__).parent.parent / 'assets/text/strings.csv'
TABLE, COUNT = 0x085ea164, 105
CREDITS, CREDIT_LINES = 0x0815a908, 169
CONVERSATIONS, CONVERSATION_COUNT, PORTRAITS = 0x0815c110, 80, 0x0815a678

SPEAKERS = {
    0: 'Guard', 1: 'Guard', 2: 'Guard', 3: 'Guard',
    4: 'Otherworld Demon', 5: 'Otherworld Demon', 6: 'Otherworld Demon',
    7: 'Cory’s younger brother', 8: 'Cory', 9: 'Lost boy', 10: 'Bubbles', 11: 'Bulma',
    12: 'Robber', 13: 'Dr Brief', 15: 'Chi-Chi', 16: 'Police officer',
    17: 'Villager', 18: 'Villager', 19: 'Villager', 20: 'Villager', 21: 'Villager',
    22: 'Villager', 23: 'Villager', 24: 'Police officer',
    30: 'Blue Demon', 31: 'Red Demon', 33: 'Girl’s father',
    34: 'Frieza', 35: 'Frieza (second form)', 36: 'Frieza (third form)',
    37: 'Frieza (final form)', 43: 'Frieza squad leader',
    44: 'Frieza general', 45: 'Frieza general', 46: 'Captain Ginyu',
    47: 'Sue', 49: 'Girl', 50: 'Gohan', 51: 'Gohan', 52: 'Goku', 54: 'Gregory',
    56: 'Ginyu Force', 57: 'Kami', 58: 'King Kai', 59: 'Otherworld Demon', 60: 'Cat', 61: 'Korin',
    62: 'Krillin', 63: 'Krillin', 64: 'Sue’s mother', 65: 'Lost boy’s father',
    66: 'Neighbor', 68: 'Namek', 69: 'Namek', 70: 'Namek', 71: 'Namek', 72: 'Young Namekian',
    73: 'Nappa', 74: 'Nurse', 75: 'Old man', 78: 'Piccolo', 79: 'Mr Popo', 82: 'Mother pterodactyl?',
    83: 'Puar', 84: 'Raditz', 89: 'Master Roshi', 91: 'Princess Snake',
    92: 'Soul', 93: 'Soul', 94: 'Soul', 95: 'Soul', 96: 'Soul', 98: 'Super Saiyan Goku',
    99: 'Tien', 102: 'Umigame ?', 103: 'Vegeta', 104: 'Vegeta', 105: 'Vegeta',
    106: 'Old sage', 108: 'Yamcha',
}
LANGUAGES = ['english', 'french', 'german', 'italian', 'spanish']
CHARSET = {
    0x87: 'À', 0x88: 'Á', 0x89: 'Ä', 0x8a: 'È', 0x8b: 'É', 0x8d: 'Œ',
    0x91: 'Ñ', 0x93: 'Ó', 0x94: 'Ö', 0x96: 'Ú', 0x98: 'Ü', 0x99: 'ß',
    0x9a: 'à', 0x9b: 'á', 0x9c: 'â', 0x9d: 'ä', 0x9e: 'ç',
    0x9f: 'è', 0xa0: 'é', 0xa1: 'ê', 0xa4: 'œ',
    0xa5: 'ì', 0xa6: 'í', 0xa7: 'î', 0xa9: 'ñ',
    0xaa: 'ò', 0xab: 'ó', 0xac: 'ô', 0xad: 'ö',
    0xae: 'ù', 0xaf: 'ú', 0xb0: 'û', 0xb1: 'ü',
    0xb2: 'Ç', 0xb4: '¡', 0xb5: '¿',
}
CONTROLS = {0x0a: '\\n', 0x09: '\\t', 0x0b: '\\v'}
REVERSE = {v: k for k, v in CHARSET.items()}

def decode(data):
    out = []
    for b in data:
        if b in CONTROLS: out.append(CONTROLS[b])
        elif b == 0x5c: out.append('\\\\')
        elif b == 0x7b: out.append('{7b}')
        elif b in CHARSET: out.append(CHARSET[b])
        elif 0x20 <= b <= 0x7a or 0x7c <= b <= 0x7e: out.append(chr(b))
        else: out.append(f'{{{b:02x}}}')
    return ''.join(out)

def encode(text):
    out = bytearray()
    for token in re.findall(r'\{[0-9a-f]{2}\}|\\.|.', text, re.S):
        if token.startswith('{'): out.append(int(token[1:3], 16))
        elif token == '\\n': out.append(0x0a)
        elif token == '\\t': out.append(0x09)
        elif token == '\\v': out.append(0x0b)
        elif token == '\\\\': out.append(0x5c)
        elif token in REVERSE: out.append(REVERSE[token])
        elif ' ' <= token <= '~': out.append(ord(token))
        else: raise ValueError(f'character missing from font : {token!r}')
    return bytes(out)

AREAS = [(0x150000, 0x1a0000), (0x1f0000, 0x200000), (0x5e0000, 0x5f0000)]

def word(rom, a):
    return unpack_from('<I', rom, a - 0x08000000)[0]

def text_at(rom, p):
    o = p - 0x08000000
    if not any(a <= o < b for a, b in AREAS) or rom[o - 1] != 0: return None
    e = rom.find(b'\0', o, o + 3000)
    if e < 0: return None
    s = rom[o:e]
    return s if all(0x20 <= b <= 0x7a or b in CONTROLS or 0x87 <= b <= 0xb5 for b in s) else None

def system_texts(rom):

    tables = [word(rom, TABLE + 4 * lang) for lang in range(5)]
    return [[word(rom, t + 4 * i) for t in tables] for i in range(COUNT)]

def runs(rom):

    found, start, length = {}, None, 0
    for i in range(0, len(rom) - 3, 4):
        if text_at(rom, unpack_from('<I', rom, i)[0]) is not None:
            if start is None: start, length = i, 0
            length += 1
        elif start is not None:
            found[0x08000000 + start] = length
            start = None
    return found

def quests(rom, found):

    tables = [word(rom, TABLE + 4 * lang) for lang in range(5)]
    arrays = sorted(a for a, n in found.items() if n == 25)

    ordered = [min(a for a in arrays if a > t) for t in tables]
    return [[word(rom, a + 4 * i) for a in ordered] for i in range(25)]

def dialogues(rom, found):

    blocks = {}
    for a, n in sorted(found.items()):
        if n == 5:
            key = tuple(word(rom, a + 4 * k) for k in range(5))
            blocks.setdefault(key, []).append(a)
    return blocks

def conversation_lines(rom):

    starts = [word(rom, CONVERSATIONS + 4 * k) for k in range(CONVERSATION_COUNT)]
    lines = {}
    for k, c in enumerate(starts):
        n = 0
        while n == 0 or c + 24 * n not in starts:
            a = c + 24 * n
            speaker = rom[a - 0x08000000]
            pointers = [word(rom, a + 4 + 4 * i) for i in range(5)]
            if speaker != 0xff or any(pointers):
                if not all(text_at(rom, p) for p in pointers): break
                lines[a + 4] = (k, n, speaker)
            n += 1
    return lines

def portrait(rom, speaker):

    import images
    d = word(rom, PORTRAITS + 4 * speaker)
    palette, data, flags = word(rom, d), word(rom, d + 4), rom[d - 0x08000000 + 8]
    raw = images.unpack(rom, data, flags)
    colors = unpack_from('<16H', rom, palette - 0x08000000)
    rgb = [bytes(((c & 31) * 255 // 31, (c >> 5 & 31) * 255 // 31, (c >> 10 & 31) * 255 // 31)) for c in colors]
    pixel = lambda x, y: raw[(y // 8 * 4 + x // 8) * 32 + y % 8 * 4 + x % 8 // 2] >> 4 * (x & 1) & 15
    return [[rgb[pixel(x, y)] for x in range(32)] for y in range(32)]

def slug(name):
    table = str.maketrans('àâäçéèêëîïôöùûüœÂÉÈÎ', 'aaaceeeeiioouuuoAEEI')
    return re.sub(r'[^a-z0-9]+', '-', name.translate(table).lower().replace('?', '')).strip('-')

def write_portraits(rom, speakers):
    import images
    folder = OUT.parent / 'portraits'
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob('*.png'): old.unlink()
    for sp in sorted(speakers):
        rows = portrait(rom, sp)
        raw = b''.join(b'\0' + b''.join(c for c in row for _ in range(4)) for row in rows for _ in range(4))
        name = slug(SPEAKERS.get(sp, '')) or 'extra'
        (folder / f'{sp:03d}-{name}.png').write_bytes(images.png(raw, 128, 128))
    return len(speakers)

def credits(rom):
    tables = [word(rom, CREDITS + 4 * lang) for lang in range(5)]
    return [[word(rom, t + 4 * i) for t in tables] for i in range(CREDIT_LINES)]

def files(rom):
    found = runs(rom)
    yield 'strings.csv', ['n'], [[i] for i in range(COUNT)], system_texts(rom)
    yield 'credits.csv', ['n'], [[i] for i in range(CREDIT_LINES)], credits(rom)
    yield 'quests.csv', ['n'], [[i] for i in range(25)], quests(rom, found)
    blocks = dialogues(rom, found)
    keys = sorted(blocks, key=lambda k: blocks[k][0])
    lines = conversation_lines(rom)
    def columns(refs):
        places = [lines[a] for a in refs if a in lines]
        join = lambda i: ' '.join(str(p[i]) for p in places)
        names = ' '.join(dict.fromkeys(SPEAKERS.get(p[2], '') for p in places))
        return [' '.join(f'{a:08x}' for a in refs), join(0), join(1), join(2), names]
    yield ('dialogues.csv', DIALOGUE_KEYS, [columns(blocks[k]) for k in keys], [list(k) for k in keys])

DIALOGUE_KEYS = ['references', 'conversation', 'line', 'speaker', 'character']

def read(rom, p):
    o = p - 0x08000000
    return rom[o:rom.index(b'\0', o)]

def main():
    rom = ROM.read_bytes()
    for name, head, ids, pointers in files(rom):
        path = OUT.parent / name
        if '--check' in sys.argv:
            with path.open(encoding='utf-8', newline='') as f:
                rows = list(csv.reader(f))[1:]
            assert len(rows) == len(pointers), (name, len(rows))
            for row, key, ps in zip(rows, ids, pointers):
                assert row[:len(key)] == [str(k) for k in key], (name, row[0])
                for lang in range(5):
                    assert encode(row[len(key) + lang]) == read(rom, ps[lang]), (name, row[0], LANGUAGES[lang])
            print(f'{name} : {len(rows)} rows x 5 languages match the ROM')
            continue
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open('w', encoding='utf-8', newline='') as f:
            w = csv.writer(f)
            w.writerow(head + LANGUAGES)
            for key, ps in zip(ids, pointers):
                w.writerow(key + [decode(read(rom, p)) for p in ps])
        unknown = sorted({b for ps in pointers for p in ps for b in read(rom, p)
                          if b >= 0x7f and b not in CHARSET or b < 0x20 and b not in CONTROLS})
        print(f'assets/text/{name} : {len(pointers)} rows, bytes without a label : {[hex(b) for b in unknown]}')
    if '--check' not in sys.argv:
        speakers = {sp for _, _, sp in conversation_lines(rom).values()}
        print(f'assets/text/portraits : {write_portraits(rom, speakers)} portraits')

if __name__ == '__main__':
    main()
