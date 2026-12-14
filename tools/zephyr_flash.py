"""Extract Zephyr CPU0 code MRAM. Never send option or OTP ranges to a probe."""
from pathlib import Path
import argparse
import struct
from intelhex import IntelHex
from elftools.elf.elffile import ELFFile
from pyocd.core.helpers import ConnectHelper
from pyocd.core.target import Target
from pyocd.flash.file_programmer import FileProgrammer
from bench import PACK, MRAM

def application(path):
    data=IntelHex()
    with path.open('rb') as f:
        elf=ELFFile(f)
        if elf.header.e_machine!='EM_ARM':
            raise ValueError('Expected an Arm ELF')
        for seg in elf.iter_segments(type='PT_LOAD'):
            addr,n=seg['p_paddr'],seg['p_filesz']
            if not n:
                continue
            if 0x02c90000<=addr and addr+n<=0x02f30000:
                print('Omitting option/OTP segment',hex(addr),n)
                continue
            if not MRAM<=addr<addr+n<=MRAM+768*1024:
                raise ValueError(f'Unexpected segment at {addr:#x}')
            data.puts(addr,seg.data())
        sp,entry=struct.unpack('<II',data.gets(MRAM,8))
        if not (0x22000000<sp<=0x22100000 and sp%8==0 and entry&1 and
                entry==elf.header.e_entry and any(a<=entry-1<b for a,b in data.segments())):
            raise ValueError('Unexpected CPU0 vectors')
    return data

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('elf',type=Path)
    parser.add_argument('--flash',action='store_true')
    parser.add_argument('--uid')
    args=parser.parse_args()
    data=application(args.elf)
    hexfile=args.elf.with_suffix('.app.hex')
    data.write_hex_file(str(hexfile))
    print(hexfile,len(data),'bytes')
    if args.flash:
        probes=ConnectHelper.get_all_connected_probes(blocking=False,unique_id=args.uid)
        if len(probes)!=1:
            raise SystemExit('Use --uid or attach a single probe')
        opts=dict(frequency=2000000,connect_mode='attach',auto_unlock=False,reset_type='sysresetreq',
                  dap_protocol='swd',resume_on_disconnect=False,target_override='r7ka8t2lf',pack=[str(PACK)])
        with ConnectHelper.session_with_chosen_probe(blocking=False,unique_id=probes[0].unique_id,options=opts) as session:
            t=session.target
            if t.read32(0xe000ed00)!=0x411fd231:
                raise ValueError('Unexpected CPU0')
            t.reset_and_halt(Target.ResetType.SYSRESETREQ)
            FileProgrammer(session,chip_erase='sector',keep_unwritten=True).program(str(hexfile))
            for a,b in data.segments():
                for pos in range(a,b,4096):
                    n=min(b-pos,4096)
                    if bytes(t.read_memory_block8(pos,n))!=data.gets(pos,n):
                        raise ValueError(f'Verify failed at {pos:#x}')
            t.reset(Target.ResetType.SYSRESETREQ)
            print('Verified application MRAM and reset CPU0')
