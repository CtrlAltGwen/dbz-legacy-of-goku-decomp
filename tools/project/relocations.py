import csv
from pathlib import Path
from struct import unpack_from

BASE = 0x08000000
CODE = (0x08000274, 0x080102ee)
DATA = 0x102f0

def routines(path=Path('tools/routines.csv')):

    with path.open() as source:
        return {int(r['address'], 16): r['symbol'] for r in csv.DictReader(source)}

def _word(rom, offset):
    return unpack_from('<I', rom, offset)[0]

def _code_pointer(value):
    return value & 1 and CODE[0] <= value < CODE[1]

def _table_like(value):
    top = value >> 24
    return top in (0, 2, 3) or (top == 8 and value < 0x08800000)

def scan(rom, names):

    pointers = [o for o in range(DATA, len(rom) - 3, 4) if _code_pointer(_word(rom, o))]
    nearby = set(pointers)
    kept, unknown = [], []
    for offset in pointers:
        neighbours = sum(_table_like(_word(rom, offset + d))
                         for d in (-8, -4, 4, 8) if 0 <= offset + d <= len(rom) - 4)
        close = any(offset + d in nearby for d in range(-64, 68, 4) if d)
        if neighbours <= 1 and not close:
            continue
        target = _word(rom, offset) & ~1
        (kept if target in names else unknown).append((offset, target))
    return kept, unknown
