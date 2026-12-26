import csv
import struct
from pathlib import Path

ROOT = Path(__file__).parent.parent
BASE, TABLE, COUNT = 0x08000000, 0x0815a91c, 22
LISTS = [0x0850b46c, 0x0850b49c, 0x0850b4cc, 0x0850b4fc, 0x0850b52c, 0x0850b55c, 0x081f67f4]
OUT = ROOT / 'data/scenes/scenes.s'
MACROS = ROOT / 'data/scenes/commands.inc'

COMMANDS = {
    'script_animate': ('animate', 'BBH', 'object, animation', 'wait for the animation to finish'),
    'script_pose': ('pose', 'BBH', 'object, pose', 'set pose immediately'),
    'script_turn': ('turn', 'BBH', 'object, direction', 'turn to face the given direction'),
    'script_costume': ('costume', 'BBH', 'object, actor', 'change the character sprite'),
    'script_conversation': ('dialogue', 'BBH', 'conversation, line',
                            'start at the specified dialogue line'),
    'script_blink': ('blink', 'I', 'object', 'blink for 64 frames then disappear'),
    'script_sound': ('sound', 'I', 'sfx', 'play a sound effect'),
    'script_image': ('image', 'I', 'number', 'show full-screen image'),
    'play_song': ('music', 'I', 'number', 'play a song'),
    'show_story': ('story', 'I', 'message', 'show text over the star field'),
    'script_move': ('move', 'Ihh', 'object, x, y', 'walk to pixel coordinates'),
    'script_move_near': ('join', 'HHhh', 'object, target, dx, dy',
                         'walk to the target plus offset'),
    'script_spawn': ('appear', 'hhBBHBBBB', 'x, y, id, condition, flag, type, message, variant, remainder',
                     'spawn an actor'),
    'script_spawn_near': ('appear_near', 'hhBBHBBBBIhh',
                          'x, y, id, condition, flag, type, message, variant, remainder, target, dx, dy',
                          'spawn next to the target'),
    'script_list': ('list', 'P', 'commands', 'execute a list of 12-byte commands'),
    'script_flash': ('lightning', '', '', 'flash white behind Goku'),
    'script_dark_fade': ('fade_black', '', '', 'fade to black'),
    'run_world': ('world', '', '', 'enter the world scene'),
}

LIST_COMMANDS = {
    'list_video': ('list_video', 'video, repeats', 'play the video repeats + 1 times'),
    'list_picture': ('list_image', 'image, duration', 'show the bitmap for the specified number of frames'),
    'list_fade': ('list_fade', '', 'fade to black'),
    'list_end': ('list_end', '', 'end the list'),
}
DIRECTIVES = {'B': '.byte', 'H': '.hword', 'h': '.hword', 'I': '.word', 'P': '.word'}

def routines():
    with (ROOT / 'tools/routines.csv').open() as f:
        return {int(r['address'], 16): r['symbol'] for r in csv.DictReader(f)}

def word(rom, a):
    return struct.unpack_from('<I', rom, a - BASE)[0]

def command_size(name):
    return 4 + struct.calcsize('<' + COMMANDS[name][1].replace('P', 'I'))

def scan(rom):

    R = routines()
    scenes = []
    for n in range(COUNT):
        count, array = word(rom, TABLE + 8 * n), word(rom, TABLE + 8 * n + 4)
        scenes.append((n, count, array, [word(rom, array + 4 * i) for i in range(count)]))
    lists = {}
    for start in LISTS:
        a, out = start, []
        while True:
            name = R[word(rom, a) - 1]
            out.append(a)
            a += 12
            if name == 'list_end':
                break
        lists[start] = out
    return scenes, lists

def objects(rom):

    R = routines()
    scenes, lists = scan(rom)
    out = {TABLE: (8 * COUNT, 'scenes', 'table')}
    for n, count, array, commands in scenes:
        if count:
            last = commands[-1]
            end = last + command_size(R[word(rom, last) - 1])
            out[commands[0]] = (end - commands[0], f'scene_{n:02d}', 'commands')
        out[array] = (4 * count, f'scene_{n:02d}_order', 'order')

    spans = sorted((a, a + 12) for cmds in lists.values() for a in cmds)
    blocks = []
    for a, b in spans:
        if blocks and a <= blocks[-1][1]:
            blocks[-1][1] = max(blocks[-1][1], b)
        else:
            blocks.append([a, b])
    for a, b in blocks:
        out[a] = (b - a, f'list_{a:08x}', 'list')
    return out

def macros():
    out = ['@ Scene commands (tools/scenes.py) : routine followed by arguments.',
           '@ remainder : padding bytes, originally zero.', '']
    for routine, (macro, fmt, fields, description) in COMMANDS.items():
        names = [f.strip() for f in fields.split(',') if f.strip()]
        params = list(names)
        directives = [DIRECTIVES[c] for c in fmt]
        if fmt in ('BBH',):
            params = names + ['remainder=0']
        out.append(f'@ {macro} {fields} : {description}')
        out.append(f'.macro {macro} ' + ', '.join(params))
        out.append(f'    .word {routine}')
        for d, p in zip(directives, params):
            out.append(f'    {d} \\{p.removesuffix("=0")}')
        out += ['.endm', '']
    for routine, (macro, fields, description) in LIST_COMMANDS.items():
        names = [f.strip() for f in fields.split(',') if f.strip()]
        out.append(f'@ {macro} {fields} : {description} (12 bytes)')
        out.append(f'.macro {macro} ' + ', '.join(names + ['a=0', 'b=0', 'c=0'][len(names):]))
        out.append(f'    .word {routine}')
        if names:
            out.append(f'    .word \\{names[0]}')
            out.append(f'    .hword \\{names[1]}, 0')
        else:
            out.append('    .word \\a')
            out.append('    .hword \\b, \\c')
        out += ['.endm', '']
    return '\n'.join(out)

def generate(rom, ref):

    R = routines()
    scenes, lists = scan(rom)
    objs = objects(rom)
    labels = {}
    for n, count, array, commands in scenes:
        for i, c in enumerate(commands):
            labels[c] = f'scene_{n:02d}_{i:02d}'
    for start in LISTS:
        labels.setdefault(start, f'list_{start:08x}')

    def name(a):
        if a in labels:
            return labels[a]
        return ref(a).replace(' ', '').removesuffix('+0x0')

    import texts
    with (ROOT / 'assets/text/dialogues.csv').open(newline='') as f:
        lines = {(int(c), int(n)): (r['character'], r['english']) for r in csv.DictReader(f)
                 for c, n in zip(r['conversation'].split(), r['line'].split())}

    def who(actor):
        return texts.SPEAKERS.get(actor) or f'actor {actor}'

    def note(routine, values):

        fields = [f.strip() for f in COMMANDS[routine][2].split(',')]
        if routine == 'script_conversation':
            speaker, text = lines.get((values[0], values[1]), ('?', ''))
            return f'  @ {speaker} : « {text[:60]}{"…" if len(text) > 60 else ""} »'
        names = [who(v) for f, v in zip(fields, values) if f in ('object', 'target', 'actor') or
                 (f == 'id' and routine.startswith('script_spawn'))]
        return f'  @ {", ".join(names)}' if names else ''

    def command(a):
        routine = R[word(rom, a) - 1]
        macro, fmt, _, _ = COMMANDS[routine]
        values = list(struct.unpack_from('<' + fmt.replace('P', 'I'), rom, a + 4 - BASE))
        comment = note(routine, values)
        if 'P' in fmt:
            values = [name(v) for v in values]
        if fmt == 'BBH' and values[-1] == 0:
            values.pop()
        return (f'{macro} ' + ', '.join(map(str, values)) if values else macro) + comment

    def list_command(a):
        routine = R[word(rom, a) - 1]
        macro = LIST_COMMANDS[routine][0]
        value, h1, h2 = struct.unpack_from('<IHH', rom, a + 4 - BASE)
        if routine in ('list_video', 'list_picture'):
            assert h2 == 0, hex(a)
            return f'{macro} {name(value)}, {h1}'
        args = [value, h1, h2]
        while args and args[-1] == 0:
            args.pop()
        return f'{macro} ' + ', '.join(map(str, args)) if args else macro

    out = ['@ Scenes : cutscene scripts and intro and ending lists.',
           '@ Generated by tools/scenes.py. Edit this file to customize the game.',
           '@ The linker places each block at its original address.',
           '@ data/rom/image.s. Commands : data/scenes/commands.inc.',
           '    .include "data/scenes/commands.inc"', '']
    for a in sorted(objs):
        size, label, kind = objs[a]
        body = []
        if kind == 'table':
            for n, count, array, _ in scenes:

                body.append(f'    .word (scene_{n:02d}_order_end - scene_{n:02d}_order) / 4, '
                            f'scene_{n:02d}_order  @ scene {n} : {count} commands')
        elif kind == 'order':
            n = int(label[6:8])
            body = [f'    .word scene_{n:02d}_{i:02d}' for i in range(size // 4)] + [f'{label}_end:']
        elif kind == 'commands':
            p = a
            while p < a + size:
                body.append(f'{labels[p]}:')
                body.append(f'    {command(p)}')
                p += command_size(R[word(rom, p) - 1])
        else:
            for p in range(a, a + size, 12):
                if p in labels and p != a:
                    body.append(f'{labels[p]}:')
                body.append(f'    {list_command(p)}')
        out += [f'.macro object_{a:08x}  @ {label}'] + body + ['.endm', '']
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text('\n'.join(out) + '\n')
    MACROS.write_text(macros() + '\n')
    return objs
