"""Pack a flat 0x02010000 application with an MRC integrity trailer into UF2."""
import binascii
from pathlib import Path
import struct
import sys

BASE = 0x02010000
LIMIT = 384 * 1024

def pack(data):
    if not 8 <= len(data) <= LIMIT - 16:
        raise ValueError("Invalid length")
    sp, pc = struct.unpack_from("<II",data)
    if not (0x22000000 < sp <= 0x22080000 and sp % 8 == 0 and pc & 1 and BASE <= pc-1 < BASE+len(data)):
        raise ValueError("Build the application at 0x02010000")
    size = (len(data)+16+255) & ~255
    payload = data.ljust(size-16,b'\xff')
    payload += struct.pack("<4sIII",b"MRC1",BASE,len(data),binascii.crc32(data))
    blocks = bytearray()
    for index in range(size//256):
        off = index*256
        blocks += struct.pack("<8I256s220xI",0x0a324655,0x9e5d5157,0,BASE+off,256,
                              index,size//256,size,payload[off:off+256],0x0ab16f30)
    return bytes(blocks)

if __name__ == "__main__":
    src, dst = map(Path,sys.argv[1:])
    encoded = pack(src.read_bytes())
    dst.write_bytes(encoded)
    print(dst,len(encoded)//512,"blocks")
