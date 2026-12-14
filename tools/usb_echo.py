"""Verify the RA8T2 development USB FS CDC echo endpoint."""
import hashlib
import serial
import time
from serial.tools.list_ports import comports

devices = [p.device for p in comports()
           if (p.vid,p.pid,p.serial_number)==(0xcafe,0x4001,'RA8T2-DEV-01')]
if len(devices)!=1:
    raise SystemExit(f'Expected one USB FS test device, found {devices}')
total=0
digest=hashlib.sha256()
with serial.Serial(devices[0],115200,timeout=2,write_timeout=2) as port:
    time.sleep(0.1)
    port.reset_input_buffer()
    for seq,n in enumerate(([1,7,63,64,65,127,128,129,255,256,512,1024]*8)):
        expected=bytes((seq*7+i*17)&255 for i in range(n))
        port.write(expected)
        reply=port.read(n)
        if expected!=reply:
            raise ValueError(('USB CDC echo mismatch',seq,n,len(reply)))
        total+=len(reply)
        digest.update(reply)
    print('USB FS CDC',port.port,'matched',seq+1,'messages,',total,'bytes SHA256',digest.hexdigest())
