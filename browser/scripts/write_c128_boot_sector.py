#!/usr/bin/env python3
"""Write a clean-room native C128 Track 1 Sector 0 'CBM' boot sector into a .d81.

Reserves Track 1 Sector 0 in the 1581 Track 40 Sector 1 BAM so neither c1541
nor runtime BREADSURF.CFG / COOKIES.DAT writes can overwrite the boot sector.

Real C128 hardware ($FF53 BOOT_CALL) and c64ermu load Track 1 Sector 0 into
Bank 0 $0B00-$0BFF. Because BREADSURF128 loads at $0801-$BEFF (overlapping
$0B00), the boot sector leaves boot_filename empty so $0B00 stays intact,
copies a tiny relocator trampoline to $CE00 + filename "BREADSURF128" to
$03BC, configures 8 KiB bottom Common RAM ($D506=$06) in native C128 MMU
mode (zero GO64), KERNAL-LOADs BREADSURF128 from the boot drive ($BA), and
jumps straight to BREADSURF128's SYS entry address.
"""

import re
import sys


D81_SIZE = 80 * 40 * 256  # 819,200 bytes
BAM1_OFFSET = (40 - 1) * 40 * 256 + 1 * 256

D64_SIZE = 683 * 256  # 174,848 bytes (standard 35-track 1541)
D71_SIZE = 2 * 683 * 256  # 349,696 bytes (standard 70-track 1571)
D64_BAM_OFFSET = 357 * 256  # Track 18 Sector 0 (17 tracks * 21 sectors)


def parse_prg_sys_entry(prg_path: str) -> int:
    with open(prg_path, "rb") as f:
        data = f.read()
    if len(data) < 12:
        raise ValueError(f"{prg_path} too small ({len(data)} bytes)")
    stub = data[2:32]
    idx = stub.find(b"\x9e")
    if idx < 0:
        raise ValueError(f"No BASIC SYS token ($9E) in {prg_path}")
    m = re.match(rb"\s*(\d+)", stub[idx + 1 :])
    if not m:
        raise ValueError(f"No SYS decimal address after $9E in {prg_path}")
    entry = int(m.group(1))
    if not (0x0800 <= entry < 0xFF00):
        raise ValueError(f"SYS address out of range: 0x{entry:04X}")
    return entry


def build_c128_boot_sector(sys_entry: int, filename: str = "BREADSURF128") -> bytes:
    sec = bytearray(256)
    sec[0:3] = b"CBM"
    sec[3] = 0x00  # load_addr lo
    sec[4] = 0x00  # load_addr hi
    sec[5] = 0x00  # load_bank = 0
    sec[6] = 0x00  # extra_sectors = 0

    msg = b"BREADSURF 128\x00"
    empty_fn = b"\x00"  # empty boot_filename so $0B00 stub is never overwritten!
    pos = 7
    sec[pos : pos + len(msg)] = msg
    pos += len(msg)
    sec[pos : pos + len(empty_fn)] = empty_fn
    pos += len(empty_fn)

    fn_bytes = filename.encode("ascii")
    if not (1 <= len(fn_bytes) <= 16):
        raise ValueError("Boot target filename must be 1..16 ASCII bytes")

    # Trampoline executed at $CE00 (above $0801..$BEFF BREADSURF128 load range):
    #   SEI
    #   LDA #$06       ; 8 KiB bottom Common RAM ($0000-$1FFF)
    #   STA $D506
    #   LDA #$0E       ; Bank 0 RAM + I/O + KERNAL ROM (native C128 MMU, zero GO64)
    #   STA $FF00
    #   CLI
    #   LDA #$01       ; logical file 1
    #   LDX $BA        ; current boot device
    #   BNE +2
    #   LDX #$08       ; fallback device 8
    #   LDY #$01       ; SA=1 (load to PRG header $0801)
    #   JSR $FFBA      ; SETLFS
    #   LDA #len(fn)
    #   LDX #<$03BC
    #   LDY #>$03BC
    #   JSR $FFBD      ; SETNAM
    #   LDA #$00       ; LOAD
    #   JSR $FFD5
    #   BCS fail       ; -> RTS on load error
    #   LDX #$FF
    #   TXS
    #   JMP sys_entry
    # fail:
    #   RTS
    tramp = bytes([
        0x78,
        0xA9, 0x06,
        0x8D, 0x06, 0xD5,
        0xA9, 0x0E,
        0x8D, 0x00, 0xFF,
        0x58,
        0xA9, 0x01,
        0xA6, 0xBA,
        0xD0, 0x02,
        0xA2, 0x08,
        0xA0, 0x01,
        0x20, 0xBA, 0xFF,
        0xA9, len(fn_bytes),
        0xA2, 0xBC,
        0xA0, 0x03,
        0x20, 0xBD, 0xFF,
        0xA9, 0x00,
        0x20, 0xD5, 0xFF,
        0xB0, 0x06,        # BCS -> fail (skip LDX/TXS/JMP = 6 bytes)
        0xA2, 0xFF,
        0x9A,
        0x4C, sys_entry & 0xFF, (sys_entry >> 8) & 0xFF,
        0x60,              # fail: RTS
    ])

    # Copy stub at $0B00 + pos (25 bytes):
    #   LDX #(len(tramp)-1)
    # lp1:
    #   LDA tramp_src,X
    #   STA $CE00,X
    #   DEX
    #   BPL lp1
    #   LDX #(len(fn)-1)
    # lp2:
    #   LDA fn_src,X
    #   STA $03BC,X
    #   DEX
    #   BPL lp2
    #   JMP $CE00
    stub_len = 25
    tramp_addr = 0x0B00 + pos + stub_len
    fn_addr = tramp_addr + len(tramp)

    copy_stub = bytes([
        0xA2, len(tramp) - 1,
        0xBD, tramp_addr & 0xFF, (tramp_addr >> 8) & 0xFF,
        0x9D, 0x00, 0xCE,
        0xCA,
        0x10, 0xF7,
        0xA2, len(fn_bytes) - 1,
        0xBD, fn_addr & 0xFF, (fn_addr >> 8) & 0xFF,
        0x9D, 0xBC, 0x03,
        0xCA,
        0x10, 0xF7,
        0x4C, 0x00, 0xCE,
    ])
    assert len(copy_stub) == stub_len

    payload = copy_stub + tramp + fn_bytes
    if pos + len(payload) > 256:
        raise ValueError(f"C128 boot sector overflow ({pos + len(payload)} > 256)")
    sec[pos : pos + len(payload)] = payload
    return bytes(sec)


def inject_d81_boot_sector(d81_path: str, prg128_path: str) -> None:
    sys_entry = parse_prg_sys_entry(prg128_path)
    with open(d81_path, "rb") as f:
        img = bytearray(f.read())
    if len(img) != D81_SIZE:
        raise ValueError(f"Expected {D81_SIZE}-byte .d81, got {len(img)}")

    t1_free_off = BAM1_OFFSET + 16
    t1_mask0_off = BAM1_OFFSET + 17
    if (img[t1_mask0_off] & 0x01) == 0:
        if img[0:3] != b"CBM":
            raise RuntimeError("Track 1 Sector 0 is already allocated by a file!")
    else:
        if img[t1_free_off] == 0:
            raise RuntimeError("Track 1 BAM free count inconsistent")
        img[t1_free_off] -= 1
        img[t1_mask0_off] &= 0xFE

    img[0:256] = build_c128_boot_sector(sys_entry)
    with open(d81_path, "wb") as f:
        f.write(img)
    print(f"Injected native C128 Track 1 Sector 0 BOOT -> BREADSURF128 (SYS ${sys_entry:04X})")


def _inject_cbm_t1s0_boot_sector(
    img_path: str, prg128_path: str, expected_size: int, ext_label: str
) -> None:
    """Reserve Track 1 Sector 0 in 1541/1571 BAM (T18S0) and write C128 'CBM' boot sector."""
    sys_entry = parse_prg_sys_entry(prg128_path)
    with open(img_path, "rb") as f:
        img = bytearray(f.read())
    if len(img) != expected_size:
        raise ValueError(
            f"Expected {expected_size}-byte {ext_label}, got {len(img)}"
        )

    t1_free_off = D64_BAM_OFFSET + 4
    t1_mask0_off = D64_BAM_OFFSET + 5
    if (img[t1_mask0_off] & 0x01) == 0:
        if img[0:3] != b"CBM":
            raise RuntimeError("Track 1 Sector 0 is already allocated by a file!")
    else:
        if img[t1_free_off] == 0:
            raise RuntimeError("Track 1 BAM free count inconsistent")
        img[t1_free_off] -= 1
        img[t1_mask0_off] &= 0xFE

    img[0:256] = build_c128_boot_sector(sys_entry)
    with open(img_path, "wb") as f:
        f.write(img)
    print(
        f"Injected native C128 Track 1 Sector 0 BOOT into {ext_label} -> "
        f"BREADSURF128 (SYS ${sys_entry:04X})"
    )


def inject_d64_boot_sector(d64_path: str, prg128_path: str) -> None:
    """Reserve Track 1 Sector 0 in 1541 BAM (T18S0) and write C128 'CBM' boot sector."""
    _inject_cbm_t1s0_boot_sector(d64_path, prg128_path, D64_SIZE, ".d64")


def inject_d71_boot_sector(d71_path: str, prg128_path: str) -> None:
    """Reserve Track 1 Sector 0 in 1571 BAM (T18S0) and write C128 'CBM' boot sector."""
    _inject_cbm_t1s0_boot_sector(d71_path, prg128_path, D71_SIZE, ".d71")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.stderr.write(
            "Usage: write_c128_boot_sector.py <breadsurf.d81|breadsurf.d71|disk.d64> <breadsurf128.prg>\n"
        )
        sys.exit(2)
    target = sys.argv[1]
    lower = target.lower()
    if lower.endswith(".d64"):
        inject_d64_boot_sector(target, sys.argv[2])
    elif lower.endswith(".d71"):
        inject_d71_boot_sector(target, sys.argv[2])
    else:
        inject_d81_boot_sector(target, sys.argv[2])
