"""Reassemble matching ARM/Thumb sections with the remaining ALGP cartridge data."""
import hashlib
from pathlib import Path
import sys

reference = Path(sys.argv[1]).read_bytes()
if hashlib.sha256(reference).hexdigest() != '269fe6686faa216567c7f1ce4c173a515d9b67450473daaa0d59fce26d8597e7':
    sys.exit('Expected an unmodified ALGP revision 0 ROM')

# ROM offset, object name, section offset, size. Skip .org gaps in heap.s.
segments = [
    (0xc0, 'reset', 0, 88),
    (0x118, 'irq', 0, 348),
    (0x274, 'entry', 0, 64),
    (0x89ec, 'mixer', 0, 864),
    (0xe8d8, 'indirect', 0, 16),
    (0xec48, 'heap', 0, 20),
    (0xee10, 'heap', 0x1c8, 0x24),
    (0xef90, 'heap', 0x348, 0x174),
    (0xf358, 'indirect', 16, 24),
]
rom = bytearray()
total = 0
for address, name, start, size in segments:
    block = Path(f'build/{name}.bin').read_bytes()[start:start + size]
    if block != reference[address:address + size]:
        sys.exit(f'{name} differs from reference in block at {address:#x}')
    rom.extend(reference[len(rom):address])
    rom.extend(block)
    total += size
rom.extend(reference[len(rom):])
if rom != reference:
    sys.exit('Final ROM mismatch')
Path('build/legacy-of-goku.gba').write_bytes(rom)
print(f'{total} assembled bytes, {len(rom) - total} reference bytes. Exact match.')
