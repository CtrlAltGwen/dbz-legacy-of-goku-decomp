import struct
from pathlib import Path
cart = Path('reference/eu.gba').read_bytes()

def huffman_end(o):

    head = struct.unpack_from('<I', cart, o)[0]
    bits, size = head & 15, head >> 8
    tree = o + 4
    pos = tree + (cart[tree] + 1) * 2
    node, produced = tree + 1, 0
    total = size * 8 // bits
    while produced < total:
        word = struct.unpack_from('<I', cart, pos)[0]
        pos += 4
        for b in range(31, -1, -1):
            n = cart[node]
            bit = word >> b & 1
            child = (node & ~1) + (n & 0x3f) * 2 + 2 + bit
            if n >> (7 - bit) & 1:
                produced += 1
                node = tree + 1
                if produced >= total:
                    break
            else:
                node = child
    return pos

def lz77_end(o):
    size, made, i = struct.unpack_from('<I', cart, o)[0] >> 8, 0, o + 4
    while made < size:
        flags = cart[i]; i += 1
        for k in range(8):
            if made >= size:
                break
            if flags & 0x80 >> k:
                made += (cart[i] >> 4) + 3; i += 2
            else:
                made += 1; i += 1
    return i

def rle_end(o):
    size, made, i = struct.unpack_from('<I', cart, o)[0] >> 8, 0, o + 4
    while made < size:
        f = cart[i]; i += 1
        if f & 0x80:
            made += (f & 0x7f) + 3; i += 1
        else:
            made += (f & 0x7f) + 1; i += (f & 0x7f) + 1
    return i
