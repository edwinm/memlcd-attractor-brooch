#!/usr/bin/env python3
"""Convert the Arduino .hex output to a .uf2 for the XIAO's UF2 bootloader.

Why this exists: arduino-cli flashes over serial DFU, which drives two abrupt
USB CDC detach/attach cycles per upload. On macOS 26.5.1 that reliably panics
com.apple.driver.usb.cdc (kernel NULL deref) and reboots the host. Dropping a
.uf2 onto the bootloader's mass-storage volume programs the board without the
CDC driver being involved at all.

Usage:
    python3 tools/hex2uf2.py firmware.ino.hex firmware.uf2
"""

import struct
import sys

UF2_MAGIC_START0 = 0x0A324655  # "UF2\n"
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILY_ID = 0x00002000
FAMILY_NRF52840 = 0xADA52840
PAYLOAD = 256


def read_hex(path):
    """Parse Intel HEX into {absolute_address: byte}."""
    mem = {}
    upper = 0
    with open(path) as fh:
        for lineno, line in enumerate(fh, 1):
            line = line.strip()
            if not line or not line.startswith(":"):
                continue
            raw = bytes.fromhex(line[1:])
            count, addr_hi, addr_lo, rectype = raw[0], raw[1], raw[2], raw[3]
            data = raw[4:4 + count]
            if (sum(raw) & 0xFF) != 0:
                raise SystemExit(f"{path}:{lineno}: bad checksum")
            addr = (addr_hi << 8) | addr_lo
            if rectype == 0x00:
                for i, b in enumerate(data):
                    mem[upper + addr + i] = b
            elif rectype == 0x01:
                break
            elif rectype == 0x04:
                upper = struct.unpack(">H", data)[0] << 16
            elif rectype == 0x02:
                upper = struct.unpack(">H", data)[0] << 4
            elif rectype in (0x03, 0x05):
                pass  # start-address records: entry point, nothing to flash
            else:
                raise SystemExit(f"{path}:{lineno}: unsupported record type {rectype:02x}")
    return mem


def to_uf2(mem):
    # Group into aligned 256-byte pages, padding gaps with 0xFF.
    pages = sorted({a & ~(PAYLOAD - 1) for a in mem})
    blocks = []
    for i, base in enumerate(pages):
        chunk = bytes(mem.get(base + off, 0xFF) for off in range(PAYLOAD))
        header = struct.pack(
            "<IIIIIIII",
            UF2_MAGIC_START0, UF2_MAGIC_START1, UF2_FLAG_FAMILY_ID,
            base, PAYLOAD, i, len(pages), FAMILY_NRF52840,
        )
        blocks.append(header + chunk + b"\x00" * (476 - PAYLOAD) +
                      struct.pack("<I", UF2_MAGIC_END))
    return b"".join(blocks)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    mem = read_hex(sys.argv[1])
    if not mem:
        raise SystemExit("no data records found")
    out = to_uf2(mem)
    with open(sys.argv[2], "wb") as fh:
        fh.write(out)
    lo, hi = min(mem), max(mem)
    print(f"{sys.argv[2]}: {len(out) // 512} blocks, "
          f"flash 0x{lo:08X}-0x{hi:08X} ({len(mem)} bytes)")


if __name__ == "__main__":
    main()
