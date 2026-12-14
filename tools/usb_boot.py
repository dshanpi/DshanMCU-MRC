"""First installation on an empty R7KA8T2LFLCAC via the Type 6 USB boot ROM."""
import argparse
import hashlib
import struct
import serial
import serial.tools.list_ports
from bench import image_info, MRAM


def exchange(dev, code, data=b'', kind=1):
    body = struct.pack('>HB', 1 + len(data), code) + data
    dev.write(bytes([kind]) + body + bytes([(-sum(body)) & 255, 3]))
    header = dev.read(3)
    if len(header) != 3 or header[0] != 129:
        raise IOError(('header', header.hex()))
    length = int.from_bytes(header[1:], 'big')
    reply = dev.read(length + 2)
    if (len(reply) != length + 2 or reply[-1] != 3 or
            (sum(header[1:]) + sum(reply[:-1])) & 255 or reply[0] != code):
        raise IOError(('packet error', len(reply), reply[:12].hex()))
    return reply[1:-2]


def read_mem(dev, addr, size):
    result = bytearray()
    for offset in range(0, size, 1024):
        length = min(1024, size - offset)
        data = exchange(dev, 0x15, struct.pack('>II', addr+offset, addr+offset+length-1))
        if len(data) != length:
            raise IOError(('read', addr+offset, len(data)))
        result.extend(data)
    return bytes(result)


def connect(dev, fresh):
    if fresh:
        dev.timeout = 0.1
        dev.reset_input_buffer()
        for _ in range(30):
            dev.write(b'\x00')
            if dev.read(1) == b'\x00':
                break
        else:
            raise IOError('No boot ROM sync')
        dev.timeout = 2
        dev.write(b'\x55')
        if dev.read(1) != b'\xc6':
            raise IOError('Unexpected boot ROM type')
    part = exchange(dev, 0x3a)[-16:].rstrip()
    area = struct.unpack('>BIIIIII', exchange(dev, 0x3b, b'\0'))
    print(dev.port, part, area)
    if part != b'R7KA8T2LFLCAC' or area[:5] != (0, MRAM, 0x020fffff, 0, 32):
        raise ValueError('Unexpected device or MRAM')


def program(dev, data):
    old = read_mem(dev, MRAM, len(data))
    for i in range(0, len(data), 32):
        if old[i:i+32] not in (b'\xff'*32, data[i:i+32]):
            raise ValueError(f'Existing firmware at {MRAM+i:#010x}, stopping')
    if old[:32] != b'\xff'*32 and old != data:
        raise ValueError('Partial image has valid vectors')
    # Leave the initial SP and reset address blank until the body has been verified.
    i = 32
    while i < len(data):
        if old[i:i+32] == data[i:i+32]:
            i += 32
            continue
        j = i+32
        while j < min(len(data), i+1024) and old[j:j+32] != data[j:j+32]:
            j += 32
        write_block(dev, MRAM+i, data[i:j])
        i = j
    if old[:32] != data[:32]:
        write_block(dev, MRAM, data[:32])


def write_block(dev, address, chunk):
    if not (MRAM <= address < address+len(chunk) <= MRAM+0x80000 and
            address % 32 == len(chunk) % 32 == 0 and len(chunk) <= 1024):
        raise ValueError('Invalid application MRAM write')
    for kind, body in ((1, struct.pack('>II', address, address+len(chunk)-1)), (129, chunk)):
        reply = exchange(dev, 0x13, body, kind)
        if len(reply) != 9 or reply[0] != 0:
            raise IOError(('write', hex(address), reply.hex()))
    if read_mem(dev, address, len(chunk)) != chunk:
        raise IOError(f'Invalid readback at {address:#010x}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fresh', action='store_true', help='Send sync after entering boot mode')
    parser.add_argument('--install', action='store_true', help='Write blank application MRAM')
    args = parser.parse_args()
    image, _ = image_info()
    size = (image.maxaddr()+1-MRAM+31) & ~31
    data = bytes(image.tobinarray(start=MRAM, size=size))
    ports = [p.device for p in serial.tools.list_ports.comports() if (p.vid,p.pid)==(0x045b,0x0261)]
    if len(ports) != 1:
        raise RuntimeError(ports)
    with serial.Serial(ports[0], 115200, timeout=2, write_timeout=2) as dev:
        connect(dev, args.fresh)
        if args.install:
            program(dev, data)
        actual = read_mem(dev, MRAM, size)
        print('Read back', len(actual), 'bytes. SHA256', hashlib.sha256(actual).hexdigest())
        if actual != data:
            raise SystemExit('Readback differs from build')
        print('Verified all bytes including reset vectors')


if __name__ == '__main__':
    main()
