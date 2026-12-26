import sys
from pathlib import Path

def checksum(header):
    return -(sum(header[0xa0:0xbd]) + 0x19) & 0xff

if __name__ == '__main__':
    path = Path(sys.argv[1])
    image = bytearray(path.read_bytes())
    image[0xbd] = checksum(image)
    path.write_bytes(image)
