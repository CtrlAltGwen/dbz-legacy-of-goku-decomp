import csv
import struct
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).parent.parent
BASE = 0x08000000
SEQUENCES, INSTRUMENTS, INSTRUMENT_TABLE = 0x0856a7d4, 0x08587d0c, 0x085b8258
SONGS, EFFECTS, EFFECT_TABLE, END = 0x085b8348, 0x085b8420, 0x085e6f18, 0x085e708c
SONG_COUNT, INSTRUMENT_COUNT, EFFECT_COUNT = 18, 20, 31

MODES = bytes.fromhex('61800470400807163425f0e1c078')
DATA = ROOT / 'data/music'
ASSETS = ROOT / 'assets/music'
BUILD = ROOT / 'build/music'
NOTE_NAMES = ['C-', 'C#', 'D-', 'D#', 'E-', 'F-', 'F#', 'G-', 'G#', 'A-', 'A#', 'B-']
FIELDS = (1, 2, 4, 8)

def objects(rom=None):
    return {SEQUENCES: (INSTRUMENTS - SEQUENCES, 'music_sequences', 'sequences'),
            INSTRUMENTS: (INSTRUMENT_TABLE - INSTRUMENTS, 'music_instruments', 'echantillons'),
            INSTRUMENT_TABLE: (12 * INSTRUMENT_COUNT, 'music_table_instruments', 'records'),
            SONGS: (12 * SONG_COUNT, 'music_songs', 'records'),
            EFFECTS: (EFFECT_TABLE - EFFECTS, 'music_effects', 'echantillons'),
            EFFECT_TABLE: (12 * EFFECT_COUNT, 'music_table_effects', 'records')}

def pointers(rom):

    word = lambda a: struct.unpack_from('<I', rom, a - BASE)[0]
    out = []
    for k in range(SONG_COUNT):
        out += [SONGS + 12 * k, SONGS + 12 * k + 4]
        orders = word(SONGS + 12 * k + 4)
        count = max(rom[orders - BASE:rom.index(255, orders - BASE)]) + 1
        out += [word(SONGS + 12 * k) + 4 * i for i in range(count)]
    out += [INSTRUMENT_TABLE + 12 * i for i in range(INSTRUMENT_COUNT)]
    out += [EFFECT_TABLE + 12 * i for i in range(EFFECT_COUNT)]
    return sorted(out)

def note_text(n):
    if n == 255:
        return '^^^'
    assert n < 120, n
    return f'{NOTE_NAMES[n % 12]}{n // 12}'

def note_value(t):
    if t == '^^^':
        return 255
    return NOTE_NAMES.index(t[:2]) + 12 * int(t[2])

def effect_text(e, p):
    if 1 <= e <= 26:
        return f'{chr(64 + e)}{p:02X}'
    assert e == 27, e
    return f'@{p:02X}'

def effect_value(t):
    return (27 if t[0] == '@' else ord(t[0]) - 64), int(t[1:], 16)

def decode(data, a):

    rows, a = data[a], a + 1
    last, out = {}, []
    for _ in range(rows):
        row = []
        while data[a]:
            b, a = data[a], a + 1
            voice, mode = b & 15, b >> 4
            if mode == 0:
                mask, a = data[a], a + 1
                last[voice] = mask
            elif mode == 1:
                mask = last[voice]
            else:
                mask = MODES[mode - 2]
            values = []
            for bit in FIELDS:
                assert not (mask & bit and mask & bit << 4), hex(mask)
                if mask & bit:
                    if bit == 8:
                        values.append((data[a], data[a + 1]))
                        a += 2
                    else:
                        values.append(data[a])
                        a += 1
                else:
                    values.append('=' if mask & bit << 4 else '.')
            row.append((voice, *values))
        out.append(row)
        a += 1
    return out, a

def cell_text(cell):
    voice, note, instrument, volume, effect = cell
    text = [str(voice),
            note if isinstance(note, str) else note_text(note),
            instrument if isinstance(instrument, str) else f'{instrument:02d}',
            volume if isinstance(volume, str) else f'{volume:02d}',
            effect if isinstance(effect, str) else effect_text(*effect)]
    return ' '.join(text)

def encode(rows):

    out = bytearray([len(rows)])
    last = {}
    for row in rows:
        for voice, *fields in row:
            mask, values = 0, bytearray()
            for bit, field in zip(FIELDS, fields):
                if field == '=':
                    mask |= bit << 4
                elif field != '.':
                    mask |= bit
                    if bit == 1:
                        values.append(note_value(field))
                    elif bit == 8:
                        values.extend(effect_value(field))
                    else:
                        values.append(int(field))
            if mask in MODES:
                out.append((MODES.index(mask) + 2) << 4 | voice)
            elif last.get(voice) == mask:
                out.append(0x10 | voice)
            else:
                out += bytes([voice, mask])
                last[voice] = mask
            out += values
        out.append(0)
    return bytes(out)

def parse_row(line):
    cells = line.split(None, 1)[1] if ' ' in line.strip() else ''
    out = []
    for cell in cells.split('|'):
        parts = cell.split()
        if not parts:
            continue
        assert len(parts) == 5, line
        out.append((int(parts[0]), *parts[1:]))
    return out

def write_wav(path, data, rate):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(1)
        w.setframerate(rate)
        w.writeframes(bytes((b + 128) & 255 for b in data))

def read_wav(path):
    with wave.open(str(path), 'rb') as w:
        if w.getnchannels() != 1 or w.getsampwidth() != 1:
            sys.exit(f'{path} : expected an 8-bit mono WAV')
        return bytes((b - 128) & 255 for b in w.readframes(w.getnframes())), w.getframerate()

def samples(rom, table, count):
    return [struct.unpack_from('<IBBHHH', rom, table + 12 * i - BASE) for i in range(count)]

def generate(rom, ref=None):
    word = lambda a: struct.unpack_from('<I', rom, a - BASE)[0]
    layout = []
    songs = []
    for k in range(SONG_COUNT):
        patterns, orders = word(SONGS + 12 * k), word(SONGS + 12 * k + 4)
        tempo, speed, zero = struct.unpack_from('<BBH', rom, SONGS + 12 * k + 8 - BASE)
        assert zero == 0
        end = rom.index(255, orders - BASE)
        sequence = list(rom[orders - BASE:end])
        count = max(sequence) + 1
        addresses = [word(patterns + 4 * i) for i in range(count)]
        lines = [f'# Song {k:02d} (tools/music.py) : tempo, speed, orders, then patterns in memory order.',
                 '# Cell: channel note instrument volume effect. Use = to repeat, . to omit.',
                 f'tempo {tempo}', f'speed {speed}', 'orders ' + ' '.join(map(str, sequence)), '']
        position = end + 1 + BASE
        for a, i in sorted((a, i) for i, a in enumerate(addresses)):
            assert a == position, (k, i, hex(a), hex(position))
            rows, after = decode(rom, a - BASE)
            assert encode([[(c[0], *(f if isinstance(f, str) else
                                       (note_text(f) if j == 0 else effect_text(*f) if j == 3 else str(f))
                                       for j, f in enumerate(c[1:])))
                            for c in r] for r in rows]) == rom[a - BASE:after], (k, i)
            lines.append(f'pattern {i}')
            for n, row in enumerate(rows):
                lines.append(f'{n:02d}  ' + ' | '.join(cell_text(c) for c in row) if row else f'{n:02d}')
            lines.append('')
            position = after + BASE
        assert -position % 4 == patterns - position and not any(rom[position - BASE:patterns - BASE])
        songs.append((orders, k))
        path = DATA / f'songs/{k:02d}.txt'
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text('\n'.join(lines))
    layout += [('song', k) for _, k in sorted(songs)]
    for kind, table, count, start, stop in (('instrument', INSTRUMENT_TABLE, INSTRUMENT_COUNT, INSTRUMENTS, INSTRUMENT_TABLE),
                                            ('effect', EFFECT_TABLE, EFFECT_COUNT, EFFECTS, EFFECT_TABLE)):
        entries = samples(rom, table, count)
        rows = []
        position = start
        for data, i in sorted((e[0], i) for i, e in enumerate(entries)):
            address, flags, zero, loop_start, loop_end, rate = entries[i]
            assert address == position and zero == 0
            write_wav(ASSETS / f'{kind}s/{i:02d}.wav', rom[address - BASE:address + loop_end - BASE], rate)
            rows.append(i)
            position += loop_end
        assert -position % 4 == stop - position and not any(rom[position - BASE:stop - BASE])
        layout += [(kind, i) for i in rows]
        with (DATA / f'{kind}s.csv').open('w', newline='') as f:
            out = csv.writer(f)
            out.writerow(['number', 'flags', 'start_loop'])
            for i, e in enumerate(entries):
                out.writerow([i, e[1], e[3]])
    with (DATA / 'layout.csv').open('w', newline='') as f:
        out = csv.writer(f)
        out.writerow(['area', 'number'])
        out.writerows(layout)
    return objects(rom)

def read_song(path):
    song = {'patterns': []}
    pattern = None
    for line in path.read_text().splitlines():
        if not line.strip() or line.startswith('#'):
            continue
        word = line.split()[0]
        if word in ('tempo', 'speed'):
            song[word] = int(line.split()[1])
        elif word == 'orders':
            song['orders'] = [int(x) for x in line.split()[1:]]
        elif word == 'pattern':
            pattern = (int(line.split()[1]), [])
            song['patterns'].append(pattern)
        else:
            pattern[1].append(parse_row(line))
    return song

def build():
    BUILD.mkdir(parents=True, exist_ok=True)
    with (DATA / 'layout.csv').open(newline='') as f:
        layout = [(r['area'], int(r['number'])) for r in csv.DictReader(f)]
    out = ['@ Music and sound effects (tools/music.py --build). Generated file.', '']
    body = []
    songs = {}
    for kind, k in layout:
        if kind != 'song':
            continue
        song = read_song(DATA / f'songs/{k:02d}.txt')
        songs[k] = song
        indices = sorted(i for i, _ in song['patterns'])
        assert indices == list(range(len(indices))), f'song {k} : patterns {indices}'
        assert all(o < len(indices) for o in song['orders']), f'song {k} : order without a pattern'
        body.append(f'song_{k:02d}_orders:')
        body.append('    .byte ' + ', '.join(map(str, song['orders'] + [255])))
        for i, rows in song['patterns']:
            data = encode(rows)
            body.append(f'song_{k:02d}_pattern_{i:02d}:')
            body += ['    .byte ' + ', '.join(str(b) for b in data[j:j + 32]) for j in range(0, len(data), 32)]
        body += ['    .balign 4, 0', f'song_{k:02d}_patterns:']
        body += [f'    .word song_{k:02d}_pattern_{i:02d}' for i in indices]
    out += [f'.macro object_{SEQUENCES:08x}  @ music_sequences : song orders and patterns'] + body + ['.endm', '']
    out += [f'.macro object_{SONGS:08x}  @ music_songs : patterns, orders, tempo, speed']
    out += [f'    .word song_{k:02d}_patterns, song_{k:02d}_orders\n    .byte {songs[k]["tempo"]}, {songs[k]["speed"]}, 0, 0'
            for k in range(SONG_COUNT)] + ['.endm', '']
    for kind, address, table, count in (('instrument', INSTRUMENTS, INSTRUMENT_TABLE, INSTRUMENT_COUNT),
                                        ('effect', EFFECTS, EFFECT_TABLE, EFFECT_COUNT)):
        with (DATA / f'{kind}s.csv').open(newline='') as f:
            fields = {int(r['number']): r for r in csv.DictReader(f)}
        assert sorted(fields) == list(range(count))
        body, entries = [], []
        for area, i in layout:
            if area != kind:
                continue
            data, rate = read_wav(ASSETS / f'{kind}s/{i:02d}.wav')
            (BUILD / f'{kind}_{i:02d}.raw').write_bytes(data)
            body += [f'{kind}_{i:02d}:', f'    .incbin "build/music/{kind}_{i:02d}.raw"']
            loop = int(fields[i]['start_loop'])
            if not loop <= len(data) < 65536:
                sys.exit(f'{kind}s/{i:02d}.wav : {len(data)} samples, loop at {loop}')
            entries.append((i, f'    .word {kind}_{i:02d}\n    .byte {fields[i]["flags"]}, 0\n'
                               f'    .hword {loop}, {len(data)}, {rate}'))
        out += [f'.macro object_{address:08x}  @ samples for {kind}s'] + body + ['    .balign 4, 0', '.endm', '']
        out += [f'.macro object_{table:08x}  @ records for {kind}s'] + [e for _, e in sorted(entries)] + ['.endm', '']
    (BUILD / 'music.s').write_text('\n'.join(out) + '\n')
    print(f'{len(songs)} songs, {sum(len(s["patterns"]) for s in songs.values())} patterns, '
          f'{INSTRUMENT_COUNT} instruments, {EFFECT_COUNT} sound effects')

if __name__ == '__main__':
    if '--build' in sys.argv:
        build()
    else:
        generate((ROOT / 'reference/eu.gba').read_bytes())
