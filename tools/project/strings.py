import argparse
import csv
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from texts import encode, LANGUAGES

ROOT = Path(__file__).parent.parent
SKIP = {'strings.csv': 1, 'credits.csv': 1, 'quests.csv': 1, 'dialogues.csv': 5}

def wanted(folder, cases):

    cells = {}
    for name in SKIP:
        with (folder / name).open(encoding='utf-8', newline='') as f:
            cells[name] = list(csv.reader(f))[1:]
    rows = {}
    for case, (_, name, row, _) in cases.items():
        rows.setdefault(name, set()).add(row)
    for name, used in rows.items():
        if len(cells[name]) != max(used) + 1:
            sys.exit(f'{name} : {len(cells[name])} rows instead of {max(used) + 1}, '
                     'preserve row order')
    out = {}
    for case, (_, name, row, lang) in cases.items():
        text = cells[name][row][SKIP[name] + lang]
        try:
            data = encode(text)
        except ValueError as e:
            sys.exit(f'{name}, row {cells[name][row][0]}, {LANGUAGES[lang]} : {e}')
        if b'\0' in data:
            sys.exit(f'{name}, row {cells[name][row][0]}, {LANGUAGES[lang]} : {{00}} not allowed')
        out[case] = data
    return out

def byte_lines(data):
    return [f'    .byte {", ".join(str(b) for b in data[i:i + 32])}' for i in range(0, len(data), 32)]

def build(folder):
    with (ROOT / 'data/strings/cases.csv').open(newline='') as f:
        cases = {int(r['case'], 16): (int(r['string'], 16), r['file'], int(r['row']), int(r['language']))
                 for r in csv.DictReader(f)}
    with (ROOT / 'data/strings/strings.csv').open(newline='') as f:
        chains = {int(r['string'], 16): bytes.fromhex(r['bytes']) for r in csv.DictReader(f)}
    want = wanted(folder, cases)
    users = {}
    for case, (chain, *_) in cases.items():
        users.setdefault(chain, []).append(case)
    asm = ['@ Strings from assets/text/ (tools/strings.py). Generated file.']
    ld = ['/* Text slots (tools/strings.py). Generated file. */']
    added, placed, changed = [], {}, 0
    for chain in sorted(chains):
        old = chains[chain]
        news = {want[c] for c in users[chain]}
        content = old
        if news != {old} and len(news) == 1 and len(next(iter(news))) <= len(old):
            new = next(iter(news))
            content = new + bytes(len(old) - len(new))
            changed += 1
            news = {content.rstrip(b'\0') if content != old else old}
        asm += [f'.macro string_{chain:08x}', f'    .global text_{chain:08x}', f'text_{chain:08x}:']
        asm += byte_lines(content + b'\0') + ['.endm']
        for case in sorted(users[chain]):
            data = want[case]
            if data == old or (content != old and data == content.rstrip(b'\0')):
                ld.append(f't_{case:08x} = text_{chain:08x};')
                continue
            if data not in placed:
                placed[data] = f'added_{len(placed)}'
                added += [f'    .global {placed[data]}', f'{placed[data]}:'] + byte_lines(data + b'\0')
            ld.append(f't_{case:08x} = {placed[data]};')
            changed += 1
    asm += ['    .section .added_strings,"a"'] + added + ['    .previous']
    (ROOT / 'build').mkdir(exist_ok=True)
    (ROOT / 'build/strings.s').write_text('\n'.join(asm) + '\n')
    (ROOT / 'build/strings.ld').write_text('\n'.join(ld) + '\n')
    size = sum(len(d) + 1 for d in placed)
    print(f'{len(chains)} strings, {len(cases)} cases : {changed} edits, '
          f'{len(placed)} strings added ({size} bytes)')

if __name__ == '__main__':
    p = argparse.ArgumentParser(description='Build text from multilingual CSV files')
    p.add_argument('--csv', type=Path, default=ROOT / 'assets/text')
    build(p.parse_args().csv)
