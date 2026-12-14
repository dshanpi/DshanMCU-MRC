import binascii
import struct
import unittest
from pack import pack, BASE, LIMIT

class TestPack(unittest.TestCase):
    def test_payload(self):
        for size in (8,240,241,256,1024,LIMIT-16):
            data=struct.pack("<II",0x22080000,BASE+5)+bytes(size-8)
            blob=pack(data)
            image=bytearray()
            for i in range(0,len(blob),512):
                block=blob[i:i+512]
                h=struct.unpack_from("<8I",block)
                self.assertEqual(h,(0x0a324655,0x9e5d5157,0,BASE+i//2,256,i//512,len(blob)//512,len(blob)//2))
                self.assertEqual(block[-4:],b"0o\xb1\x0a")
                image += block[32:288]
            self.assertEqual(image[:size],data)
            self.assertEqual(struct.unpack("<4sIII",image[-16:]),(b'MRC1',BASE,size,binascii.crc32(data)))
    def test_reject(self):
        for sp,pc in [(0,BASE+1),(0x22080000,BASE+2),(0x22080000,0x02000001),(0x22080000,BASE+9)]:
            with self.assertRaises(ValueError):
                pack(struct.pack("<II",sp,pc))
        with self.assertRaises(ValueError):
            pack(bytes(LIMIT))
if __name__ == "__main__":
    unittest.main()
