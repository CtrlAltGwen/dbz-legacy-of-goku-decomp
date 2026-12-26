import csv
from pathlib import Path
from struct import unpack_from

BASE = 0x08000000
DATA = 0x080102f0
END = 0x087e4a84

PINNED = []

def moved(address):

    return DATA <= address <= END and not any(a <= address < b for a, b in PINNED)

def excluded(kinds=('compressed', 'dma_video', 'byte'), path=Path('tools/data_reads.csv')):

    if not path.exists():
        return []
    with path.open() as f:
        return sorted((int(r['start'], 16), int(r['end'], 16))
                      for r in csv.DictReader(f) if r['type'] in kinds)

def pointers(rom):

    skip = excluded()
    found, k = [], 0
    for offset in range(0, END - BASE, 4):
        address = BASE + offset
        while k < len(skip) and skip[k][1] <= address:
            k += 1
        if k < len(skip) and skip[k][0] < address + 4 and address < skip[k][1]:
            continue
        if moved(unpack_from('<I', rom, offset)[0]):
            found.append(offset)
    return found

if __name__ == '__main__':
    from pathlib import Path
    rom = Path('reference/eu.gba').read_bytes()
    found = pointers(rom)
    print(len(found), 'words point to relocated data')
