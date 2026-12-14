"""Independently compare M85 PX4 integrals with desktop double precision math."""
import argparse
from binascii import crc_hqx
from math import isfinite, pi
import struct
import serial
from serial.tools.list_ports import comports

def cross(a,b):
    return [a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]]

def capture(port):
    buf=bytearray()
    while True:
        data=port.read(1200)
        if not data:
            raise TimeoutError("no USB IMU data")
        buf+=data
        while len(buf)>=60:
            if buf[:4]!=b'M8I2' or crc_hqx(buf[:58],0xffff)!=int.from_bytes(buf[58:60],'little'):
                raise ValueError("invalid frame, sequence alignment or checksum")
            yield struct.unpack_from('<4sII3h3ihH6fH',buf)
            del buf[:60]

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--frames',type=int,default=1000)
p.add_argument('--port')
args=p.parse_args()
devices=[i.device for i in comports() if (i.vid,i.pid)==(0xcafe,0x4001) and (not args.port or args.port==i.device)]
if len(devices)!=1 or args.frames<4:
    raise SystemExit("connect one MRC in PX4 mode, choose at least four frames")
max_da=max_dv=0.0
with serial.Serial(devices[0],115200,timeout=1) as port:
    for n,frame in enumerate(capture(port)):
        _,seq,ms,ax,ay,az,gx,gy,gz,t,us,*values=frame
        if not all(isfinite(x) for x in values) or not 1000<=us<=50000:
            raise ValueError("nonfinite or invalid dt")
        dt=us*1e-6
        a=[v*0.00980665 for v in (ax,-ay,-az)]
        g=[v*pi/180000 for v in (gx,-gy,-gz)]
        if n:
            if (seq-prev)&0xffffffff!=1:
                raise ValueError("lost frame")
            dv=[(x+y)*dt/2 for x,y in zip(a,last_a)]
            da=[(x+y)*dt/2 for x,y in zip(g,last_g)]
            if n>1:
                expected=[x+y/12 for x,y in zip(da,cross(last_da,da))]
                max_da=max(max_da,max(abs(x-y) for x,y in zip(expected,values[:3])))
                max_dv=max(max_dv,max(abs(x-y) for x,y in zip(dv,values[3:6])))
            last_da=da
        else:
            start=ms
        last_a,last_g,prev=a,g,seq
        if n+1==args.frames:
            break
print(f'{n+1} USB frames over {(ms-start)&0xffffffff} ms. No CRC or sequence errors.')
print(f'Max absolute errors: {max_da:.4g} rad, {max_dv:.4g} m/s')
if max_da>1e-7 or max_dv>1e-6:
    raise ValueError('unexpected PX4 delta')
