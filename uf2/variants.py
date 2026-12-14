"""Rebuild MRC applications from tested Git revisions for the USB bootloader."""
import argparse
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

from elftools.elf.elffile import ELFFile
from pack import BASE, LIMIT, pack

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "variants"
REVISIONS = {
    "main": "2639ac8a1cbc7e52038868ba752324de70071b9e",
    "micro-ros": "3974ba72b094c9314b394acfec2b1c684fe91336",
    "dual-core": "1335c53cca9a500228367ab0b684dd0520c47dc3",
    "px4": "cf44824ff8b6e60c614943c4969b1fcf137616ba",
}


def payload(path, zephyr=False):
    """Extract initialized MRAM only. Preserve the CPU0/CPU1 gap as 0xff."""
    data = bytearray()
    with path.open("rb") as stream:
        elf = ELFFile(stream)
        if elf.header.e_machine != "EM_ARM" or not elf.little_endian:
            raise ValueError("Expected a little-endian Arm ELF")
        segments = sorted(elf.iter_segments(type="PT_LOAD"), key=lambda s: s["p_paddr"])
        for seg in segments:
            addr, n = seg["p_paddr"], seg["p_filesz"]
            if not n:
                continue
            if zephyr and 0x02C90000 <= addr < addr + n <= 0x02F30000:
                continue  # Renesas option settings and OTP must never enter the UF2 file.
            if not BASE + len(data) <= addr < addr + n <= BASE + LIMIT - 16:
                raise ValueError(f"Unsafe or overlapping segment at {addr:#x}")
            if not data and addr != BASE:
                raise ValueError("Link application at 0x02010000")
            data.extend(b"\xff" * (addr - BASE - len(data)))
            data.extend(seg.data())
        if len(data) < 8 or struct.unpack_from("<I", data, 4)[0] != elf.header.e_entry:
            raise ValueError("Reset vector and entry point differ")
    return bytes(data)


def export(name, path):
    data = payload(path, name == "zephyr")
    uf2 = pack(data)
    (OUT / (name + ".bin")).write_bytes(data)
    (OUT / (name + ".uf2")).write_bytes(uf2)
    shutil.copyfile(path, OUT / (name + ".elf"))
    print(name, len(data), "bytes,", len(uf2) // 512, "blocks,", hashlib.sha256(uf2).hexdigest())


def build(name, px4):
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp)
        archive = subprocess.check_output(
            ["git", "archive", REVISIONS[name], "firmware"], cwd=ROOT)
        subprocess.run(["tar", "-xf", "-"], cwd=base, input=archive, check=True)
        (base / "vendor").symlink_to(ROOT / "vendor", target_is_directory=True)
        linker = base / "firmware" / "memory.ld"
        text = linker.read_text()
        original = "0x02000000, LENGTH = 512K"
        if text.count(original) != 1:
            raise ValueError("Unexpected MRAM layout")
        linker.write_text(text.replace(original, "0x02010000, LENGTH = 384K"))
        subprocess.run(["make", "-s", "-C", "firmware", "-j4", f"PX4_DIR={px4.resolve()}"],
                       cwd=base, check=True)
        export(name, base / "build" / "ra8t2.elf")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", choices=[*REVISIONS, "zephyr"])
    parser.add_argument("--px4-dir", type=Path, default=ROOT / "vendor" / "PX4-Autopilot")
    parser.add_argument("--zephyr-elf", type=Path, help="Zephyr ELF built with FLASH_LOAD_OFFSET=0x10000")
    args = parser.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    if args.name == "zephyr":
        if not args.zephyr_elf:
            parser.error("zephyr requires --zephyr-elf")
        export(args.name, args.zephyr_elf)
    else:
        build(args.name, args.px4_dir)
