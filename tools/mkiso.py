#!/usr/bin/env python3
"""Build a bootable Breeze ISO image.

Layout: ISO 9660 volume (for the file system) + El Torito "no emulation"
boot entry pointing at a 2048-byte boot image produced by the kernel build.
The kernel itself is stored as a plain extent right after the boot image and
its LBA / size are patched into the boot image before the ISO is written.

Usage:
    python tools/mkiso.py --boot build/boot.bin --kernel build/kernel.bin \
        --out dist/breeze.iso
"""

from __future__ import annotations

import argparse
import struct
import sys
import time
from pathlib import Path

SECTOR = 2048
MAGIC = 0xB002B002

OFF_LBA = 0x7E0
OFF_SECTORS = 0x7E4
OFF_BYTES = 0x7E8
OFF_MAGIC = 0x7EC

PVD_LBA = 16
BOOT_RECORD_LBA = 17
TERMINATOR_LBA = 18
CATALOG_LBA = 19
BOOT_IMAGE_LBA = 20
KERNEL_LBA = 21


def both16(value: int) -> bytes:
    return struct.pack("<H", value) + struct.pack(">H", value)


def both32(value: int) -> bytes:
    return struct.pack("<I", value) + struct.pack(">I", value)


def date7(when: time.struct_time) -> bytes:
    return bytes(
        [
            max(0, when.tm_year - 1900) & 0xFF,
            when.tm_mon,
            when.tm_mday,
            when.tm_hour,
            when.tm_min,
            when.tm_sec,
            0,
        ]
    )


def date17(when: time.struct_time) -> bytes:
    text = (
        f"{when.tm_year:04d}{when.tm_mon:02d}{when.tm_mday:02d}"
        f"{when.tm_hour:02d}{when.tm_min:02d}{when.tm_sec:02d}00"
    )
    return text.encode("ascii") + b"\x00"


def dir_record(
    name: bytes,
    extent: int,
    size: int,
    flags: int,
    when: time.struct_time,
) -> bytes:
    namelen = len(name)
    length = 33 + namelen
    if length % 2:
        length += 1
    rec = bytearray(length)
    rec[0] = length
    rec[1] = 0
    rec[2:10] = both32(extent)
    rec[10:18] = both32(size)
    rec[18:25] = date7(when)
    rec[25] = flags
    rec[26] = 0
    rec[27] = 0
    rec[28:32] = both16(1)
    rec[32] = namelen
    rec[33 : 33 + namelen] = name
    return bytes(rec)


def path_table_entry(name: bytes, extent: int, parent: int, big_endian: bool) -> bytes:
    order = ">" if big_endian else "<"
    rec = (
        bytes([len(name), 0])
        + struct.pack(order + "I", extent)
        + struct.pack(order + "H", parent)
        + name
    )
    if len(rec) % 2:
        rec += b"\x00"
    return rec


def build_pvd(
    total_sectors: int,
    root_lba: int,
    root_size: int,
    path_table_size: int,
    l_path_lba: int,
    m_path_lba: int,
    when: time.struct_time,
) -> bytes:
    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[7:39] = b"BREEZE".ljust(32, b" ")
    pvd[40:72] = b"BREEZE_OS".ljust(32, b" ")
    pvd[80:88] = both32(total_sectors)
    pvd[120:124] = both16(1)
    pvd[124:128] = both16(1)
    pvd[128:132] = both16(SECTOR)
    pvd[132:140] = both32(path_table_size)
    pvd[140:144] = struct.pack("<I", l_path_lba)
    pvd[148:152] = struct.pack(">I", m_path_lba)
    root = dir_record(b"\x00", root_lba, root_size, 0x02, when)
    pvd[156 : 156 + len(root)] = root
    pvd[190:318] = b"BREEZE_OS".ljust(128, b" ")
    pvd[318:446] = b"BREEZE_BUILD".ljust(128, b" ")
    pvd[446:574] = b"BREEZE_MKISO".ljust(128, b" ")
    pvd[574:702] = b"BREEZE MKISO 1.0".ljust(128, b" ")
    pvd[702:739] = b" " * 37
    pvd[739:776] = b" " * 37
    pvd[776:813] = b" " * 37
    pvd[813:830] = date17(when)
    pvd[830:847] = date17(when)
    pvd[847:864] = b"0" * 16 + b"\x00"
    pvd[864:881] = b"0" * 16 + b"\x00"
    pvd[881] = 1
    return bytes(pvd)


def build_boot_record(catalog_lba: int) -> bytes:
    rec = bytearray(SECTOR)
    rec[0] = 0
    rec[1:6] = b"CD001"
    rec[6] = 1
    rec[7:39] = b"EL TORITO SPECIFICATION".ljust(32, b"\x00")
    rec[71:75] = struct.pack("<I", catalog_lba)
    return bytes(rec)


def build_terminator() -> bytes:
    rec = bytearray(SECTOR)
    rec[0] = 255
    rec[1:6] = b"CD001"
    rec[6] = 1
    return bytes(rec)


def build_catalog(boot_image_lba: int) -> bytes:
    catalog = bytearray(SECTOR)

    validation = bytearray(32)
    validation[0] = 0x01  # validation entry header id
    validation[1] = 0x00  # platform: 80x86
    validation[4:28] = b"BREEZE BOOT CATALOG".ljust(24, b"\x00")
    validation[30] = 0x55
    validation[31] = 0xAA
    words = struct.unpack("<16H", bytes(validation))
    checksum = (-sum(words)) & 0xFFFF
    struct.pack_into("<H", validation, 28, checksum)
    catalog[0:32] = validation

    entry = bytearray(32)
    entry[0] = 0x88  # bootable
    entry[1] = 0x00  # no emulation
    struct.pack_into("<H", entry, 2, 0x0000)  # load segment 0 -> 0x07C0
    entry[4] = 0  # system type
    entry[5] = 0
    struct.pack_into("<H", entry, 6, 4)  # 4 * 512 byte sectors = 2048 bytes
    struct.pack_into("<I", entry, 8, boot_image_lba)
    catalog[32:64] = entry

    # Final section header entry (optional but tolerated by every BIOS).
    section = bytearray(32)
    section[0] = 0x91
    section[1] = 0x00
    struct.pack_into("<H", section, 2, 1)
    section[4:28] = b"BREEZE".ljust(24, b"\x00")
    catalog[64:96] = section

    return bytes(catalog)


def patch_boot_image(boot: bytes, lba: int, sectors: int, nbytes: int) -> bytes:
    if len(boot) != SECTOR:
        raise SystemExit(f"boot image must be exactly {SECTOR} bytes, got {len(boot)}")
    magic = struct.unpack_from("<I", boot, OFF_MAGIC)[0]
    if magic != MAGIC:
        raise SystemExit(
            f"boot image magic mismatch: 0x{magic:08X} != 0x{MAGIC:08X}"
        )
    patched = bytearray(boot)
    struct.pack_into("<I", patched, OFF_LBA, lba)
    struct.pack_into("<I", patched, OFF_SECTORS, sectors)
    struct.pack_into("<I", patched, OFF_BYTES, nbytes)
    return bytes(patched)


def build(boot_path: Path, kernel_path: Path, out_path: Path) -> dict:
    boot = boot_path.read_bytes()
    kernel = kernel_path.read_bytes()
    if not kernel:
        raise SystemExit("kernel.bin is empty")

    when = time.localtime()
    kernel_sectors = (len(kernel) + SECTOR - 1) // SECTOR

    readme_text = (
        "Breeze OS\r\n"
        "=========\r\n\r\n"
        "This ISO is a tiny x86 operating system written in C++.\r\n\r\n"
        f"kernel.bin : {len(kernel)} bytes, {kernel_sectors} sectors\r\n"
        f"boot image : LBA {BOOT_IMAGE_LBA}\r\n"
        f"kernel LBA : {KERNEL_LBA}\r\n\r\n"
        "Build again from the project root:\r\n"
        "  powershell -ExecutionPolicy Bypass -File scripts/build.ps1\r\n"
    ).encode("ascii")
    readme_sectors = (len(readme_text) + SECTOR - 1) // SECTOR

    readme_lba = KERNEL_LBA + kernel_sectors
    l_path_lba = readme_lba + readme_sectors
    m_path_lba = l_path_lba + 1
    root_lba = m_path_lba + 1
    total_sectors = root_lba + 1

    l_path_table = path_table_entry(b"\x00", root_lba, 1, big_endian=False)
    assert len(l_path_table) == 10
    m_path_table = path_table_entry(b"\x00", root_lba, 1, big_endian=True)

    root_dir = bytearray(SECTOR)
    offset = 0
    for rec in (
        dir_record(b"\x00", root_lba, SECTOR, 0x02, when),
        dir_record(b"\x01", root_lba, SECTOR, 0x02, when),
        dir_record(b"KERNEL.BIN;1", KERNEL_LBA, len(kernel), 0x00, when),
        dir_record(b"README.TXT;1", readme_lba, len(readme_text), 0x00, when),
    ):
        root_dir[offset : offset + len(rec)] = rec
        offset += len(rec)
    if offset > SECTOR:
        raise SystemExit("root directory does not fit in one sector")

    image = bytearray(total_sectors * SECTOR)
    image[PVD_LBA * SECTOR : (PVD_LBA + 1) * SECTOR] = build_pvd(
        total_sectors,
        root_lba,
        SECTOR,
        len(l_path_table),
        l_path_lba,
        m_path_lba,
        when,
    )
    image[BOOT_RECORD_LBA * SECTOR : (BOOT_RECORD_LBA + 1) * SECTOR] = build_boot_record(
        CATALOG_LBA
    )
    image[TERMINATOR_LBA * SECTOR : (TERMINATOR_LBA + 1) * SECTOR] = build_terminator()
    image[CATALOG_LBA * SECTOR : (CATALOG_LBA + 1) * SECTOR] = build_catalog(
        BOOT_IMAGE_LBA
    )
    image[BOOT_IMAGE_LBA * SECTOR : (BOOT_IMAGE_LBA + 1) * SECTOR] = patch_boot_image(
        boot, KERNEL_LBA, kernel_sectors, len(kernel)
    )
    image[KERNEL_LBA * SECTOR : KERNEL_LBA * SECTOR + len(kernel)] = kernel
    image[readme_lba * SECTOR : readme_lba * SECTOR + len(readme_text)] = readme_text
    image[l_path_lba * SECTOR : l_path_lba * SECTOR + len(l_path_table)] = l_path_table
    image[m_path_lba * SECTOR : m_path_lba * SECTOR + len(m_path_table)] = m_path_table
    image[root_lba * SECTOR : (root_lba + 1) * SECTOR] = root_dir

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(bytes(image))
    return {
        "total_sectors": total_sectors,
        "kernel_lba": KERNEL_LBA,
        "kernel_sectors": kernel_sectors,
        "root_lba": root_lba,
    }


def verify(path: Path) -> None:
    data = path.read_bytes()
    if len(data) % SECTOR:
        raise SystemExit("ISO size is not a multiple of 2048")

    pvd = data[PVD_LBA * SECTOR : (PVD_LBA + 1) * SECTOR]
    if pvd[0] != 1 or pvd[1:6] != b"CD001":
        raise SystemExit("PVD is missing")
    total = struct.unpack_from("<I", pvd, 80)[0]
    if total != len(data) // SECTOR:
        raise SystemExit("volume space size mismatch")
    root_lba = struct.unpack_from("<I", pvd, 156 + 2)[0]
    root_size = struct.unpack_from("<I", pvd, 156 + 10)[0]

    boot_record = data[BOOT_RECORD_LBA * SECTOR : (BOOT_RECORD_LBA + 1) * SECTOR]
    if boot_record[7:39] != b"EL TORITO SPECIFICATION".ljust(32, b"\x00"):
        raise SystemExit("El Torito boot record is missing")
    catalog_lba = struct.unpack_from("<I", boot_record, 71)[0]

    catalog = data[catalog_lba * SECTOR : (catalog_lba + 1) * SECTOR]
    if catalog[0] != 0x01 or catalog[30] != 0x55 or catalog[31] != 0xAA:
        raise SystemExit("boot catalog validation entry is invalid")
    words = struct.unpack_from("<16H", catalog, 0)
    if sum(words) & 0xFFFF:
        raise SystemExit("boot catalog checksum is invalid")
    if catalog[32] != 0x88 or catalog[33] != 0x00:
        raise SystemExit("boot catalog initial entry is not a no-emulation entry")
    image_lba = struct.unpack_from("<I", catalog, 40)[0]
    if data[image_lba * SECTOR : image_lba * SECTOR + 2] == b"":
        raise SystemExit("boot image extent is outside the image")

    root = data[root_lba * SECTOR : root_lba * SECTOR + root_size]
    names = []
    offset = 0
    while offset < len(root):
        length = root[offset]
        if length == 0:
            break
        namelen = root[offset + 32]
        names.append(root[offset + 33 : offset + 33 + namelen])
        offset += length
    if b"KERNEL.BIN;1" not in names:
        raise SystemExit("KERNEL.BIN is missing from the root directory")

    print(
        f"verified: {path} ({len(data)} bytes, {total} sectors, "
        f"boot image LBA {image_lba}, root LBA {root_lba})"
    )


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Build a bootable Breeze ISO")
    parser.add_argument("--boot", required=True)
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--no-verify", action="store_true")
    args = parser.parse_args(argv)

    out = Path(args.out)
    info = build(Path(args.boot), Path(args.kernel), out)
    print(
        "built: {out} ({sectors} sectors, kernel at LBA {lba}, {n} sectors)".format(
            out=out,
            sectors=info["total_sectors"],
            lba=info["kernel_lba"],
            n=info["kernel_sectors"],
        )
    )
    if not args.no_verify:
        verify(out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
