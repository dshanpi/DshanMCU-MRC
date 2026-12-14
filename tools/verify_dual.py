"""Measure live M85/M33 clocks against host time and verify the IMU mailbox."""
from time import perf_counter, sleep
import argparse
import re
import serial
from pyocd.core.helpers import ConnectHelper
from pyocd.core.target import Target
from bench import PACK, image_info

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('port')
p.add_argument('--uid')
p.add_argument('--samples',type=int,default=10)
args=p.parse_args()
if not 3<=args.samples<=600:
    p.error('choose 3..600 samples')
image,status=image_info()
opts=dict(frequency=2000000,connect_mode='attach',auto_unlock=False,target_override='r7ka8t2lf',
          pack=[str(PACK)],resume_on_disconnect=False,dap_protocol='swd')
probes=ConnectHelper.get_all_connected_probes(blocking=False,unique_id=args.uid)
if len(probes)!=1:
    raise SystemExit('Connect one probe or use --uid')
with ConnectHelper.session_with_chosen_probe(blocking=False,unique_id=probes[0].unique_id,options=opts) as s:
    t=s.target
    for a,b in image.segments():
        for pos in range(a,b,4096):
            n=min(b-pos,4096)
            if bytes(t.read_memory_block8(pos,n))!=image.gets(pos,n):
                raise ValueError(f'image mismatch at {pos:#x}')
    with serial.Serial(args.port,115200,timeout=.15) as port:
        for _ in range(4):
            port.read(2048)
        port.reset_input_buffer()
        t.reset(Target.ResetType.SYSRESETREQ)
        sleep(1.9)
        if (t.read32(status)!=4 or t.read32(0x22080000)!=0x410fd214 or
                t.read32(0x4001e020)!=0x32233432 or t.read16(0x4001e024)!=0x2220 or
                t.read8(0x40002008)!=1 or t.read32(0x4000f044)!=0x02040000):
            raise ValueError('clock, SRAM or CPU1 start failure')
        def sample():
            before=perf_counter()
            a=t.read32(0xe0001004)
            b=t.read32(0x22080008)
            return (before+perf_counter())/2,a,b
        prev=sample()
        lines=bytearray()
        total=[0,0,0]
        for _ in range(args.samples):
            sleep(.9)
            lines+=port.read(2048)
            cur=sample()
            dt=cur[0]-prev[0]
            if dt>3.5:
                raise ValueError('host delayed, possible DWT wrap')
            total[0]+=dt
            for index in (1,2):
                total[index]+=(cur[index]-prev[index])&0xffffffff
            prev=cur
        hz0,hz1=total[1]/total[0],total[2]/total[0]
        print(f'Host {total[0]:.4f} s, DWT0 {hz0/1e6:.3f} MHz, DWT1 {hz1/1e6:.3f} MHz')
        if abs(hz0/1e9-1)>.01 or abs(hz1/250e6-1)>.01:
            raise ValueError('clock rate out of range')
        last=0
        for line in lines.decode('ascii',errors='replace').splitlines():
            m=re.search(r'IMU=6A ST=3F mg2=(\d+) seq=(\d+) ack=(\d+) errors=0 fault=0',line)
            if not m:
                continue
            print(line)
            mag,seq,ack=map(int,m.groups())
            if mag==0 or seq!=ack or seq!=last+1:
                raise ValueError('IMU exchange mismatch')
            last=seq
        if last<args.samples:
            raise ValueError('insufficient consecutive successful samples')
