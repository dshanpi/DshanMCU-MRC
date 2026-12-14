"""Read live CPU0 diagnostics and optionally exercise isolated loopback fixtures."""
import argparse
import binascii
from pathlib import Path
import sys
from contextlib import nullcontext
from time import monotonic, sleep
import struct

import serial
from elftools.elf.elffile import ELFFile
from pyocd.core.helpers import ConnectHelper
from pyocd.core.target import Target

from bench import ELF, PACK, image_info


def wait_for(predicate, timeout):
    start = monotonic()
    while not predicate():
        if monotonic()-start > timeout:
            raise TimeoutError("Board did not finish the requested operation")
        sleep(0.03)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--uid')
    parser.add_argument('--uf2-elf', type=Path,
                        help='matching relocated main or micro-ros application ELF, never the loader')
    parser.add_argument('--pwm', action='store_true', help='only when motors and servo are unplugged')
    parser.add_argument('--can-phy', action='store_true', help='isolated fixture only')
    parser.add_argument('--can-wiring', action='store_true', help='short pulses on isolated J1 only')
    parser.add_argument('--console', help='capture UART2 on reset, e.g. COM81')
    parser.add_argument('--reset', action='store_true')
    parser.add_argument('--breakpoint', action='store_true')
    parser.add_argument('--can', action='store_true', help='J1 isolated H-H and L-L jumpers required')
    parser.add_argument('--rs485', action='store_true', help='J2 isolated A-A and B-B jumpers required')
    parser.add_argument('--sdram', action='store_true', help='fill and verify external 32 MiB scratch RAM')
    parser.add_argument('--repeat', type=int, default=1)
    args = parser.parse_args()
    if not 1 <= args.repeat <= 100:
        parser.error('repeat must be between 1 and 100')
    with (args.uf2_elf or ELF).open('rb') as stream:
        sym = {s.name: s['st_value'] for s in ELFFile(stream).get_section_by_name('.symtab').iter_symbols()}
    if not {'board_status', 'bus_request', 'dac_loop', 'fixture_result', 'dram'} <= sym.keys():
        parser.error("Use a main or micro-ros diagnostic ELF with symbols")
    if args.uf2_elf:
        from intelhex import IntelHex
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'uf2'))
        from variants import BASE, payload
        from pack import pack
        data = payload(args.uf2_elf)
        pack(data)  # validate vector table, stack and payload length
        image = IntelHex()
        image.puts(BASE, data)
        status = sym['board_status']
    else:
        image, status = image_info()
    options = {'frequency': 2000000, 'connect_mode': 'attach', 'auto_unlock': False,
               'target_override': 'r7ka8t2lf', 'pack':[str(PACK)],
               'resume_on_disconnect':False, 'dap_protocol':'swd', 'reset_type':'sysresetreq'}
    probes = ConnectHelper.get_all_connected_probes(blocking=False, unique_id=args.uid)
    if len(probes)!=1:
        raise SystemExit('Connect a single probe or select --uid')
    session = ConnectHelper.session_with_chosen_probe(blocking=False, unique_id=probes[0].unique_id, options=options)
    if not session:
        raise SystemExit("USBToolBox not found")
    with session, (serial.Serial(args.console,115200,timeout=0.1) if args.console else nullcontext()) as console:
        t = session.target
        def words(name,n):
            return t.read_memory_block32(sym[name],n)
        if t.read32(0xe000ed00) != 0x411fd231:
            raise ValueError('Expected Cortex-M85 r1p1')
        if args.uf2_elf:
            tag = t.read_memory_block32(BASE-32, 4)
            if tag != [0x3143524d, BASE, len(data), binascii.crc32(data)]:
                raise ValueError("UF2 application metadata differs from ELF")
        for a,b in image.segments():
            for i in range(a,b,8192):
                n = min(8192,b-i)
                if bytes(t.read_memory_block8(i,n)) != image.gets(i,n):
                    raise ValueError(f'Firmware mismatch at {i:#x}')
        print('DAPLink CPU0 0x411FD231, verified',len(image),'bytes of application MRAM')
        if console:
            stop = monotonic()+0.7
            while monotonic()<stop:
                console.read(4096)
            console.reset_input_buffer()
        if args.reset or console:
            t.reset(Target.ResetType.SYSRESETREQ)
            sleep(0.2)
        wait_for(lambda:t.read32(0xe000ed08)==image.minaddr() and t.read32(status)==4,6)
        if console:
            start = monotonic()
            data = bytearray()
            while monotonic()-start<3:
                data.extend(console.read(1024))
            banner = data.rfind(b'DShanMCU RA8T2')
            if banner<0:
                raise ValueError('UART2 banner missing')
            print(data[banner:].decode('ascii').strip())
        if args.breakpoint:
            bp = sym['board_sample'] & ~1
            t.halt()
            try:
                if not t.set_breakpoint(bp,Target.BreakpointType.HW):
                    raise ValueError('No hardware breakpoint available')
                t.resume()
                wait_for(lambda:t.get_state()==Target.State.HALTED,2)
                if t.read_core_register('pc')!=bp:
                    raise ValueError('Unexpected PC')
                print(f'Hardware breakpoint board_sample hit at {bp:#010x}')
            finally:
                t.remove_breakpoint(bp)
                t.resume()
        def request(code, timeout=2):
            if t.read32(sym['bus_request']):
                raise ValueError('Pending bench command')
            t.write32(sym['buses']+56,0)
            t.write32(sym['bus_request'],code)
            t.flush()
            wait_for(lambda:t.read32(sym['buses']+56)==code,timeout)
            return words('buses',15)
        dac=words('dac_loop',18)
        print('DAC0 -> ADC0, ADC1 internal',dac[:9],dac[9:])
        expected=[x*16 for x in (256,512,1024,1536,2048,2560,3072,3584,3840)]*2
        if any(abs(x-y)>512 for x,y in zip(dac,expected)):
            raise ValueError('DAC/ADC internal path fails bench tolerance')
        if args.pwm:
            print('GPT quadrature enable mask, counts',words('gpt_ready',1),words('encoder_count',4))
            for cmd in (4,5,6,7,2):
                t.write32(sym['fixture_result']+4,0)
                t.write32(sym['fixture_request'],cmd)
                t.flush()
                wait_for(lambda:t.read32(sym['fixture_result']+4)==1,2)
                result=words('fixture_result',10)
                print('PWM', 'servo' if cmd==2 else cmd-3, 'period/high (cycles), direction',result[4:])
                if result[0]!=cmd or result[3]:
                    raise ValueError(('PWM',result))
        if args.can_phy:
            print('CAN transceiver loop',request(3)[4:6])
            if words('buses',6)[4:6]!=[3,3]:
                raise ValueError('CAN transceiver loop failed')
        if args.can_wiring:
            request(7)
            print('J1 RX levels',*[hex(x) for x in words('can_levels',6)])
        for i in range(args.repeat):
            if args.rs485:
                if request(1)[1]!=3:
                    raise ValueError('RS485 CRC or timeout')
            if args.can:
                v=request(2)
                if v[6]!=15 or v[13]!=63 or any(v[9:11]) or (v[11]|v[12])>>16:
                    raise ValueError(('CAN result',v))
        if args.rs485:
            print('RS485 115200 8N1 CRC-16, valid frames per direction',16*args.repeat)
        if args.can:
            print('CAN 500k and FD+BRS 500k/2M, valid frames per direction per format',16*args.repeat)
            print('CANopen boot-up / NMT / heartbeat / expedited SDO / abort / PDO rounds',args.repeat)
        if args.sdram:
            request(6,35)
            if words('dram',3)!=[7,33554432,0]:
                raise ValueError(('SDRAM',words('dram',6)))
        print('SDRAM stage/bytes/errors',words('dram',3))
        print('SCI-int RS485-wire CAN0-int CAN1-int CAN0-phy CAN1-phy CAN-wire steps ERFL STS CANopen done')
        print(' '.join(hex(x) for x in words('buses',15)))
        adc=words('analog',16)
        print('ADC stage/timeouts/scans',adc[:3], 'raw AN000/001/004/005/006',adc[3:8],
              'calibration errors',adc[8],'invalid mask',hex(adc[9]))
        print('ADC0/1 signed internal self-diagnosis', [struct.unpack('<h',struct.pack('<H',x&65535))[0] for x in adc[10:]])
        print('Vref raw, nominal 5V [mV], motor groups and bus [mA, -1 invalid]',
              [x if x!=0xffffffff else -1 for x in words('analog',21)[16:]])
        a=words('board_status',42)
        print('IMU id, self-test, samples, read errors',hex(a[8]),hex(a[25]),a[23],a[24])
        print('IMU self-test deltas (mg, mdps)',a[32:38])
        print('PHY IDs and BMSR',*[hex(x) for x in a[17:19]+a[38:40]])
        print('NOR JEDEC',hex(a[16]),'OLED ack',a[11],'UART drops',a[13])
        sleep(0.8)
        b=words('board_status',6)
        print('RTOS beats',a[5],b[5],'fault/CFSR/HFSR',b[1:4])
        if a[5]==b[5] or any(b[1:4]):
            raise ValueError('CPU0 heartbeat/fault check failed')
        if console:
            console.reset_input_buffer()
            print(console.read_until(b'CAN-wire=',size=1200).decode('ascii',errors='replace')+
                  console.readline().decode('ascii',errors='replace').strip())


if __name__=='__main__':
    main()
