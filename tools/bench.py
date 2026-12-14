"""DAPLink bench commands for the RA8T2 CPU0. Run with the project venv."""
import argparse
import struct
from pathlib import Path
from time import sleep

from elftools.elf.elffile import ELFFile
from intelhex import IntelHex
from pyocd.core.helpers import ConnectHelper
from pyocd.core.target import Target
from pyocd.flash.file_programmer import FileProgrammer

ROOT = Path(__file__).resolve().parents[1]
HEX = ROOT / "build/ra8t2.hex"
ELF = ROOT / "build/ra8t2.elf"
PACK = ROOT / "tools/Renesas.RA_DFP.6.7.0.pack"
MRAM = 0x02000000
PARTS = ["r7ka8t2ad", "r7ka8t2af", "r7ka8t2cd", "r7ka8t2cf", "r7ka8t2lf"]


def image_info():
    image = IntelHex(str(HEX))
    spans = image.segments()
    if not spans or spans[0][0] != MRAM or spans[-1][1] > MRAM + 512 * 1024:
        raise ValueError("HEX must contain only internal application MRAM")
    with ELF.open("rb") as stream:
        elf = ELFFile(stream)
        symbols = elf.get_section_by_name(".symtab")
        status = symbols.get_symbol_by_name("board_status")[0]["st_value"]
        stack, entry = struct.unpack("<II", image.gets(MRAM, 8))
        if not (0x22000000 < stack <= 0x22080000 and stack % 8 == 0 and
                entry & 1 and entry == elf.header.e_entry):
            raise ValueError("Unexpected CPU0 reset vector")
        rebuilt = IntelHex()
        for segment in elf.iter_segments(type="PT_LOAD"):
            if segment["p_filesz"]:
                rebuilt.puts(segment["p_paddr"], segment.data())
        if spans != rebuilt.segments() or any(image.gets(a,b-a) != rebuilt.gets(a,b-a) for a,b in spans):
            raise ValueError("ELF and HEX differ")
    return image, status


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=["check-image", "identify", "flash", "status"])
    parser.add_argument("--uid", help="DAPLink serial number")
    parser.add_argument("--target", choices=PARTS, help="Installed part family, from the chip marking")
    args = parser.parse_args()
    if args.command == "flash" and not args.target:
        parser.error("flash requires --target")
    if args.command != "identify":
        image, status = image_info()
        print(f"MRAM image verified: {len(image)} bytes at 0x{MRAM:08x}")
    if args.command == "check-image":
        return
    options = {"frequency": 2000000, "connect_mode": "attach", "auto_unlock": False,
               "reset_type": "sysresetreq", "dap_protocol":"swd",
               "resume_on_disconnect": False, "target_override": args.target or "cortex_m"}
    if args.target:
        options["pack"] = [str(PACK)]
    probes = ConnectHelper.get_all_connected_probes(blocking=False, unique_id=args.uid)
    if len(probes) != 1:
        raise SystemExit(f"Found {len(probes)} matching probes. Connect one USBToolsBox or select --uid.")
    session = ConnectHelper.session_with_chosen_probe(blocking=False, unique_id=probes[0].unique_id,
                                                       options=options)
    if session is None:
        raise SystemExit("Probe disconnected before session open")
    with session:
        target = session.target
        cpuid = target.read32(0xe000ed00)
        print(f"Probe {session.probe.unique_id}, CPU0 CPUID 0x{cpuid:08x}")
        if (cpuid >> 4) & 0xfff != 0xd23:
            raise SystemExit("Expected Arm Cortex-M85 on CPU0")
        if args.command == "flash":
            target.reset_and_halt(Target.ResetType.SYSRESETREQ)
            FileProgrammer(session, chip_erase="sector", keep_unwritten=True).program(str(HEX))
            for start,end in image.segments():
                for addr in range(start,end,1024):
                    size = min(end-addr,1024)
                    if bytes(target.read_memory_block8(addr,size)) != image.gets(addr,size):
                        raise SystemExit(f"Read-back mismatch at 0x{addr:08x}")
            target.reset(Target.ResetType.SYSRESETREQ)
            print("MRAM read-back verified; CPU0 reset")
        elif args.command == "status":
            fields = ("boot_stage fault_line cfsr hfsr cpuid heartbeat keys encoder_ab imu_id imu_ok "
                      "oled_addr oled_ok uart_ok rx_drops ros_online published nor_jedec phy0_id phy1_id").split()
            for _ in range(3):
                values = target.read_memory_block32(status,len(fields))
                print(" ".join(f"{key}=0x{val:x}" for key,val in zip(fields,values)))
                sleep(0.5)


if __name__ == "__main__":
    main()
