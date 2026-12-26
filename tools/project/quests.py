import csv
import struct
from pathlib import Path

ROOT = Path(__file__).parent.parent
BASE, TABLE, COUNT = 0x08000000, 0x08569e24, 75
OUT = ROOT / 'data/quests/quests.s'
MACROS = ROOT / 'data/quests/records.inc'

CONDITIONS = {
    0x08191768: ('cond_obstacle', 'block the area until the flag is set',
                 'B:flag b:map H:a H:b H:c'),
    0x08191778: ('cond_local', 'setup local action',
                 'B:flag b:map H:a H:b H:c H:d H:e'),
    0x081917a8: ('cond_object', 'give specific item',
                 'B:flag b:map B:object B:target B:conversation B:line H:remainder'),
    0x081917d8: ('cond_element', 'spawn map object',
                 'B:flag b:map B:a B:sprite h:x0 h:y0 h:x1 h:y1'),
    0x081917f8: ('cond_actor', 'spawn pending actor',
                 'B:flag b:map B:a B:b H:c H:d H:e H:f'),
    0x08191808: ('cond_category', 'give category item',
                 'B:flag b:map B:category B:target B:conversation B:line H:remainder'),
    0x08191818: ('cond_area', 'register area',
                 'B:flag b:map H:a I:action h:x0 h:y0 h:x1 h:y1 B:modes B:id B:arg B:remainder'),
    0x08191830: ('cond_event2', 'match event two',
                 'B:flag b:map B:target B:remainder'),
    0x08191840: ('cond_event1', 'match event one',
                 'B:flag b:map B:target B:remainder'),
    0x08191858: ('cond_quest', 'match quest start',
                 'B:flag b:map B:quest B:remainder'),
    0x08191868: ('cond_event3', 'match progress event',
                 'B:flag b:map B:type B:value'),
    0x08191880: ('cond_exchange', 'exchange event',
                 'B:flag b:map B:object B:target B:conversation B:line H:a H:b H:c'),
}
ACTIONS = {
    0x08191758: ('act_dialogue', 'start record dialogue',
                 'B:conversation B:line H:remainder'),
    0x08191760: ('act_collect', 'pick up item', 'B:object B:a H:b'),
    0x08191788: ('act_scene', 'script cutscene', 'B:scene B:a H:b'),
    0x08191790: ('act_speed', 'speed up', 'B:value B:a H:b'),
    0x08191798: ('act_music', 'play record music',
                 'B:song B:a H:b'),
    0x081917a0: ('act_map', 'apply record data', 'I:map h:a h:b'),
    0x081917b8: ('act_change_scene', 'switch record scene', ''),
    0x081917c0: ('act_bit', 'set record bit', 'B:bit B:a H:b'),
    0x081917c8: ('act_notify', 'notify map objects',
                 'b:map B:target H:a'),
    0x081917d0: ('act_state', 'set state byte', 'B:index B:value H:a'),
    0x081917e8: ('act_fighter', 'replace map fighter',
                 'B:map B:object B:appearance B:a'),
    0x081917f0: ('act_passage', 'setup map area',
                 'h:x0 h:y0 h:x1 h:y1 b:map B:a H:b'),
    0x08191828: ('act_experience', 'gain experience', 'I:points'),
    0x08191850: ('act_area', 'spawn area',
                 'b:map B:sprite H:a I:action h:x0 h:y0 h:x1 h:y1 B:modes B:id B:arg B:remainder I:b'),
    0x08191878: ('act_message', 'script message',
                 'b:map B:a H:b I:c I:d I:e I:f'),
}
KINDS = {**CONDITIONS, **ACTIONS}
FORMATS = {'B': '<B', 'b': '<b', 'H': '<H', 'h': '<h', 'I': '<I'}
DIRECTIVES = {'B': '.byte', 'b': '.byte', 'H': '.hword', 'h': '.hword', 'I': '.word'}

def fields(kind):
    return [f.split(':') for f in KINDS[kind][2].split()]

def size_of(kind):
    return 4 + sum(struct.calcsize(FORMATS[c]) for c, _ in fields(kind))

def routines():
    with (ROOT / 'tools/routines.csv').open() as f:
        return {int(r['address'], 16): r['symbol'] for r in csv.DictReader(f)}

def word(rom, a):
    return struct.unpack_from('<I', rom, a - BASE)[0]

def scan(rom):

    out = []
    for n in range(COUNT):
        q = word(rom, TABLE + 4 * n)
        title, c, cp, a, ap = struct.unpack_from('<5I', rom, q - BASE)
        out.append((q, title, cp, [word(rom, cp + 4 * i) for i in range(c)],
                    ap, [word(rom, ap + 4 * i) for i in range(a)]))
    return out

def spans(addresses, sizes):

    out = []
    for a in sorted(addresses):
        if out and a == out[-1][1]:
            out[-1][1] = a + sizes[a]
        else:
            out.append([a, a + sizes[a]])
    return out

def objects(rom):

    quests = scan(rom)
    out = {TABLE: (4 * COUNT, 'quests', 'table'),
           quests[0][0]: (20 * COUNT, 'quests_records', 'quests'),
           quests[0][2]: (4 * sum(len(q[3]) for q in quests), 'quests_conditions', 'conditions_order'),
           quests[0][4]: (4 * sum(len(q[5]) for q in quests), 'quests_actions', 'actions_order')}
    assert [q[0] for q in quests] == [quests[0][0] + 20 * i for i in range(COUNT)]

    for key, at in ((2, 3), (4, 5)):
        expected = quests[0][key]
        for q in quests:

            assert q[key] == (expected if q[at] else 0), hex(q[key])
            expected += 4 * len(q[at])
    for kind, key in (('conditions', 3), ('actions', 5)):
        sizes = {a: size_of(word(rom, a)) for q in quests for a in q[key]}
        for a, b in spans(sizes, sizes):
            out[a] = (b - a, f'{kind}_{a:08x}', kind)
    return out

def macros(ref, R):
    out = ['@ Quest records (tools/quests.py): method table followed by fields.',
           '@ Conditions (cond_*) : completion flag and applicable map.',
           '@ Actions (act_*) : run once when all conditions are met.',
           '@ Fields a, b, c are unknown. Remainder contains padding bytes.', '']
    for kind, (macro, description, spec) in KINDS.items():
        names = [n for _, n in fields(kind)]
        out.append(f'@ {macro} {", ".join(names)} : {description}')
        out.append(f'.macro {macro} ' + ', '.join(names))
        out.append(f'    .word {ref(kind)}')
        for (c, n) in fields(kind):
            out.append(f'    {DIRECTIVES[c]} \\{n}')
        out += ['.endm', '']
    return '\n'.join(out)

def generate(rom, ref):

    R = routines()
    quests = scan(rom)
    objs = objects(rom)
    labels = {}
    for n, (q, _, cp, conds, ap, acts) in enumerate(quests):
        for i, c in enumerate(conds):
            labels[c] = f'cond_{n:02d}_{i:02d}'
        for i, a in enumerate(acts):
            labels[a] = f'act_{n:02d}_{i:02d}'
    assert len(set(labels.values())) == len(labels)

    with (ROOT / 'assets/text/quests.csv').open(newline='') as f:
        titles = {int(r['n']): r['english'] for r in csv.DictReader(f)}
    with (ROOT / 'assets/text/dialogues.csv').open(newline='') as f:
        lines = {(int(c), int(n)): (r['character'], r['english']) for r in csv.DictReader(f)
                 for c, n in zip(r['conversation'].split(), r['line'].split())}

    def pointer(value):

        if BASE <= value < BASE + len(rom):
            if value - 1 in R:
                return R[value - 1]
            if value in labels:
                return labels[value]
            return ref(value).replace(' ', '').removesuffix('+0x0')
        return str(value)

    def note(kind, values):
        macro = KINDS[kind][0]
        named = dict(zip([n for _, n in fields(kind)], values))
        if 'conversation' in named and 'line' in named:
            speaker, text = lines.get((named['conversation'], named['line']), ('?', ''))
            return f'  @ {speaker} : « {text[:60]}{"…" if len(text) > 60 else ""} »'
        return ''

    def record(a):
        kind = word(rom, a)
        values, p = [], a + 4
        for c, _ in fields(kind):
            (v,) = struct.unpack_from(FORMATS[c], rom, p - BASE)
            p += struct.calcsize(FORMATS[c])
            values.append(v)
        comment = note(kind, values)
        shown = [pointer(v) if c == 'I' and BASE <= v < BASE + len(rom) else str(v)
                 for (c, _), v in zip(fields(kind), values)]
        macro = KINDS[kind][0]
        return (f'{macro} ' + ', '.join(shown) if shown else macro) + comment

    def title(n):
        t = quests[n][1]
        return f'  @ {titles[t - 1]}' if t else '  @ untitled'

    out = ['@ Quests : records, conditions and actions.',
           '@ Generated by tools/quests.py. Edit this file to customize the game.',
           '@ The linker places each block at its original address.',
           '@ data/rom/image.s. Records : data/quests/records.inc.',
           '    .include "data/quests/records.inc"', '']
    for a in sorted(objs):
        size, label, kind = objs[a]
        body = []
        if kind == 'table':
            body = [f'    .word quest_{n:02d}' for n in range(COUNT)]
        elif kind == 'quests':
            for n, (q, t, cp, conds, ap, acts) in enumerate(quests):
                body.append(f'quest_{n:02d}:{title(n)}')
                body.append(f'    .word {t}, (quest_{n:02d}_conditions_end - quest_{n:02d}_conditions) / 4, '
                            + (f'quest_{n:02d}_conditions' if conds else '0'))
                body.append(f'    .word (quest_{n:02d}_actions_end - quest_{n:02d}_actions) / 4, '
                            + (f'quest_{n:02d}_actions' if acts else '0'))
        elif kind in ('conditions_order', 'actions_order'):
            key = 'cond' if kind == 'conditions_order' else 'act'
            for n, quest in enumerate(quests):
                refs = quest[3] if key == 'cond' else quest[5]
                body.append(f'quest_{n:02d}_{"conditions" if key == "cond" else "actions"}:{title(n)}')
                body += [f'    .word {labels[r]}' for r in refs]
                body.append(f'quest_{n:02d}_{"conditions" if key == "cond" else "actions"}_end:')
        else:
            p = a
            while p < a + size:
                body.append(f'{labels[p]}:')
                body.append(f'    {record(p)}')
                p += size_of(word(rom, p))
        out += [f'.macro object_{a:08x}  @ {label}'] + body + ['.endm', '']
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text('\n'.join(out) + '\n')
    MACROS.write_text(macros(lambda a: ref(a).replace(' ', '').removesuffix('+0x0'), R) + '\n')
    return objs

if __name__ == '__main__':
    rom = (ROOT / 'reference/eu.gba').read_bytes()
    for a, (size, label, kind) in sorted(objects(rom).items()):
        print(f'{a:08X} {size:6d} {label} {kind}')
