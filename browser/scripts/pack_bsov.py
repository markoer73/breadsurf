#!/usr/bin/env python3
# BreadSurf 64 - Pack raw 6502 overlay payload into verified "BSOV" container.
# Matches breadsurf/browser/src/core/overlay_mgr.c byte-for-byte.
import struct
import sys

def bs_ovl_checksum(data: bytes) -> int:
    s1 = 0xA5
    s2 = 0x5A
    for b in data:
        s1 = (s1 + b) & 0xFF
        s2 ^= s1
    return ((s2 << 8) | s1) & 0xFFFF

def main() -> int:
    if len(sys.argv) != 5:
        print(f"Usage: {sys.argv[0]} <ovl_id> <load_addr_hex> <in_raw> <out_ovl>", file=sys.stderr)
        return 2
    ovl_id = int(sys.argv[1], 0)
    load_addr = int(sys.argv[2], 0)
    in_path, out_path = sys.argv[3], sys.argv[4]

    with open(in_path, "rb") as f:
        payload = f.read()

    if len(payload) == 0 or len(payload) > (8192 - 12):
        print(f"ERROR: overlay payload size {len(payload)} out of range [1..8180]", file=sys.stderr)
        return 1

    csum = bs_ovl_checksum(payload)
    header = struct.pack("<4sBBHHH", b"BSOV", ovl_id & 0xFF, 0, len(payload), csum, load_addr)
    with open(out_path, "wb") as f:
        f.write(header)
        f.write(payload)

    print(f"Packed BSOV overlay id={ovl_id} load=0x{load_addr:04X} payload={len(payload)}B total={len(header)+len(payload)}B csum=0x{csum:04X}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
