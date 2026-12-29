#!/usr/bin/env python3
"""Pack BreadSurf 64/128 editions & BSOV overlays into a 1 MiB Magic Desk (CRT Type 19) image.

Bank layout (128 x 8 KiB = 1,048,576 bytes ROM, matching HARDWARE_CONTRACT.md Section 3):
  Bank  0      ( 8 KiB): C64 Cold-Boot Stub (CBM80 at $8000) + $033C Trampoline + "BSDI" Dir at $8100
  Bank  1      ( 8 KiB): Native C128 Cold-Boot Stub ("CBM" at $8007, /EXROM=1, /GAME=1) + Dir at $8100
  Banks  2.. 7 (48 KiB): BREADSURF (40-col Text Edition)
  Banks  8..13 (48 KiB): BREADSURF80 (80-col VIC-II Hi-Res Edition)
  Banks 14..21 (64 KiB): BREADSURF128 (Native C128 VDC 2 MHz Edition)
  Banks 22..23 (16 KiB): DHCP
  Banks 24..25 (16 KiB): SETUP
  Banks 26..27 (16 KiB): LAUNCHER
  Banks 28..29 (16 KiB): PROTOCOLS
  Banks 30..39 (80 KiB): "BSOV" Overlays (WEB, COOKIES, GOPHER, IRC, FEED, CSS, JS)
  Banks 40..127: Reserved expansion (static assets, future clean-room utilities)
"""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import struct
from typing import Dict, List, Tuple

NUM_BANKS = 128
BANK_SIZE = 8192
CRT_TYPE_MAGIC_DESK = 19
DIR_OFFSET = 0x0100  # $8100 in Bank 0 & Bank 1
DIR_ENTRY_SIZE = 24


class PackCrtError(Exception):
  """Raised when input PRGs/OVLs violate Magic Desk bank or header contracts."""


# Canonical bank slots: (filename, dir_name, start_bank, max_banks, is_prg)
BANK_MAP: List[Tuple[str, str, int, int, bool]] = [
    ("breadsurf.prg", "BREADSURF", 2, 6, True),        # Banks 2..7   (48 KiB)
    ("breadsurf80.prg", "BREADSURF80", 8, 6, True),    # Banks 8..13  (48 KiB)
    ("breadsurf128.prg", "BREADSURF128", 14, 8, True), # Banks 14..21 (64 KiB)
    ("dhcp.prg", "DHCP", 22, 2, True),                 # Banks 22..23 (16 KiB)
    ("setup.prg", "SETUP", 24, 2, True),               # Banks 24..25 (16 KiB)
    ("launcher.prg", "LAUNCHER", 26, 2, True),         # Banks 26..27 (16 KiB)
    ("protocols.prg", "PROTOCOLS", 28, 2, True),       # Banks 28..29 (16 KiB)
    ("web.ovl", "WEB.OVL", 30, 1, False),              # Bank 30 (8 KiB)
    ("cookies.ovl", "COOKIES.OVL", 31, 1, False),      # Bank 31 (8 KiB)
    ("gopher.ovl", "GOPHER.OVL", 32, 1, False),        # Bank 32 (8 KiB)
    ("irc.ovl", "IRC.OVL", 33, 1, False),              # Bank 33 (8 KiB)
    ("feed.ovl", "FEED.OVL", 34, 1, False),            # Bank 34 (8 KiB)
    ("css.ovl", "CSS.OVL", 35, 1, False),              # Bank 35 (8 KiB)
    ("js.ovl", "JS.OVL", 36, 1, False),                # Bank 36 (8 KiB)
]


class MiniAsm6502:
  """Minimal two-pass 6502 assembler with verified relative branch resolution."""

  def __init__(self, origin: int) -> None:
    self.origin = origin
    self.buf = bytearray()
    self.labels: Dict[str, int] = {}
    self.rel_fixups: List[Tuple[int, str]] = []
    self.abs_fixups: List[Tuple[int, str]] = []

  @property
  def pc(self) -> int:
    return self.origin + len(self.buf)

  def label(self, name: str) -> None:
    self.labels[name] = self.pc

  def emit(self, *vals: int) -> None:
    for v in vals:
      self.buf.append(v & 0xFF)

  def emit16(self, val: int) -> None:
    self.buf.append(val & 0xFF)
    self.buf.append((val >> 8) & 0xFF)

  def branch(self, opcode: int, target: str) -> None:
    self.emit(opcode)
    self.rel_fixups.append((len(self.buf), target))
    self.emit(0x00)

  def jmp_label(self, target: str) -> None:
    self.emit(0x4C)
    self.abs_fixups.append((len(self.buf), target))
    self.emit16(0x0000)

  def finalize(self) -> bytes:
    for off, target in self.rel_fixups:
      next_pc = self.origin + off + 1
      delta = self.labels[target] - next_pc
      if delta < -128 or delta > 127:
        raise PackCrtError(f"6502 branch out of range to {target}: {delta}")
      self.buf[off] = delta & 0xFF
    for off, target in self.abs_fixups:
      addr = self.labels[target]
      self.buf[off] = addr & 0xFF
      self.buf[off + 1] = (addr >> 8) & 0xFF
    return bytes(self.buf)


def parse_prg_header(data: bytes, name: str) -> Tuple[int, int, bytes]:
  """Return (load_addr, entry_addr, raw_payload) from a C64/C128 PRG."""
  if len(data) < 4:
    raise PackCrtError(f"PRG '{name}' too small ({len(data)} bytes)")
  load_addr = struct.unpack_from("<H", data, 0)[0]
  payload = data[2:]
  # Scan BASIC SYS token ($9E) within first 24 bytes for exact machine-code entry point
  entry_addr = load_addr
  sys_idx = payload[:24].find(b"\x9e")
  if sys_idx != -1:
    tail = payload[sys_idx + 1 : sys_idx + 10]
    m = re.match(rb"\s*(\d+)", tail)
    if m:
      entry_addr = int(m.group(1).decode("ascii"))
  return load_addr, entry_addr, payload


def _build_trampoline_033c() -> bytes:
  """Build fast 256-byte page-loop Magic Desk copy trampoline executing at $033C.

  Zero-page inputs initialized by Bank 0 / Bank 1 boot stub:
    $FB/$FC = dst_ptr (PRG load_addr, arbitrary alignment)
    $FD/$FE = src_ptr ($8000, always 256-byte page-aligned)
    $02     = cur_bank (start_bank)
    $03/$04 = rem_len (payload byte length: rem_hi * 256 + rem_lo)
    $05/$06 = entry_addr (SYS jump target)

  Runs at 16 cycles/byte (~0.75 s for a 47 KiB PRG at stock 1 MHz PAL,
  ~0.38 s on C128 2 MHz, < 0.04 s at 20 MHz SuperCPU).
  """
  a = MiniAsm6502(0x033C)
  a.emit(0x78)                    # SEI
  a.emit(0xA5, 0x02)              # LDA $02 (cur_bank)
  a.emit(0x8D, 0x00, 0xDE)        # STA $DE00 (select Magic Desk bank)
  a.emit(0xA5, 0x04)              # LDA $04 (full 256-byte pages remaining)
  a.branch(0xF0, "tail")          # BEQ tail
  a.emit(0xA0, 0x00)              # LDY #$00
  a.label("page_loop")
  a.emit(0xB1, 0xFD)              # LDA ($FD),Y (read ROML page $8000-$9F00)
  a.emit(0x91, 0xFB)              # STA ($FB),Y (write through to C64 RAM)
  a.emit(0xC8)                    # INY
  a.branch(0xD0, "page_loop")     # BNE page_loop
  a.emit(0xE6, 0xFC)              # INC $FC (dst_ptr += 256)
  a.emit(0xE6, 0xFE)              # INC $FE (src_ptr += 256)
  a.emit(0xA5, 0xFE)              # LDA $FE
  a.emit(0xC9, 0xA0)              # CMP #$A0 (crossed 8 KiB bank boundary?)
  a.branch(0xD0, "no_bank")       # BNE no_bank
  a.emit(0xA9, 0x80)              # LDA #$80
  a.emit(0x85, 0xFE)              # STA $FE
  a.emit(0xE6, 0x02)              # INC $02 (next 8 KiB bank)
  a.emit(0xA5, 0x02)              # LDA $02
  a.emit(0x8D, 0x00, 0xDE)        # STA $DE00
  a.label("no_bank")
  a.emit(0xC6, 0x04)              # DEC $04
  a.branch(0xD0, "page_loop")     # BNE page_loop (Y is already $00!)
  a.label("tail")
  a.emit(0xA6, 0x03)              # LDX $03 (trailing bytes 0..255)
  a.branch(0xF0, "done")          # BEQ done
  a.emit(0xA0, 0x00)              # LDY #$00
  a.label("tail_loop")
  a.emit(0xB1, 0xFD)              # LDA ($FD),Y
  a.emit(0x91, 0xFB)              # STA ($FB),Y
  a.emit(0xC8)                    # INY
  a.emit(0xCA)                    # DEX
  a.branch(0xD0, "tail_loop")     # BNE tail_loop
  a.label("done")
  a.emit(0x18)                    # CLC -> set BASIC VARTAB ($2D/$2E) = end of PRG
  a.emit(0xA5, 0xFB)
  a.emit(0x65, 0x03)
  a.emit(0x85, 0x2D)
  a.emit(0xA5, 0xFC)
  a.emit(0x69, 0x00)
  a.emit(0x85, 0x2E)
  a.emit(0xA9, 0x80)              # LDA #$80 -> unmap Magic Desk ROM (/EXROM=1)!
  a.emit(0x8D, 0x00, 0xDE)        # STA $DE00
  a.emit(0x58)                    # CLI
  a.emit(0x6C, 0x05, 0x00)        # JMP ($0005) -> entry_addr
  return a.finalize()


def _build_bank0_c64_stub(default_entry: dict, dir_bytes: bytes) -> bytearray:
  """Build Bank 0 (8 KiB): C64 CBM80 cold-boot stub + $033C trampoline + BSDI directory."""
  bank = bytearray([0xFF] * BANK_SIZE)
  tramp = _build_trampoline_033c()
  tramp_off = 0x0060
  if len(tramp) > 0xA0:
    raise PackCrtError(f"Trampoline too large: {len(tramp)} bytes")

  # $8000..$8008: C64 CBM80 header
  struct.pack_into("<HH", bank, 0, 0x8009, 0x8009)
  bank[4:9] = bytes([0xC3, 0xC2, 0xCD, 0x38, 0x30])  # CBM80

  # $8009: Cold-boot initialization, copy trampoline -> $033C, populate ZP, JMP $033C
  a = MiniAsm6502(0x8009)
  a.emit(0x78)                    # SEI
  a.emit(0xA2, 0xFF, 0x9A)        # LDX #$FF; TXS
  a.emit(0xD8)                    # CLD
  a.emit(0x20, 0x84, 0xFF)        # JSR $FF84 (IOINIT)
  a.emit(0x20, 0x87, 0xFF)        # JSR $FF87 (RAMTAS)
  a.emit(0x20, 0x8A, 0xFF)        # JSR $FF8A (RESTOR)
  a.emit(0x20, 0x81, 0xFF)        # JSR $FF81 (CINT)
  a.emit(0xA2, len(tramp) - 1)    # LDX #(len-1)
  a.label("cp")
  a.emit(0xBD, tramp_off & 0xFF, 0x80)  # LDA $8060,X
  a.emit(0x9D, 0x3C, 0x03)              # STA $033C,X
  a.emit(0xCA)                          # DEX
  a.branch(0x10, "cp")                  # BPL cp

  load_addr = default_entry["load_addr"]
  plen = default_entry["payload_len"]
  entry_addr = default_entry["entry_addr"]
  start_bank = default_entry["start_bank"]

  a.emit(0xA9, load_addr & 0xFF, 0x85, 0xFB)
  a.emit(0xA9, (load_addr >> 8) & 0xFF, 0x85, 0xFC)
  a.emit(0xA9, 0x00, 0x85, 0xFD)
  a.emit(0xA9, 0x80, 0x85, 0xFE)
  a.emit(0xA9, start_bank & 0x7F, 0x85, 0x02)
  a.emit(0xA9, plen & 0xFF, 0x85, 0x03)
  a.emit(0xA9, (plen >> 8) & 0xFF, 0x85, 0x04)
  a.emit(0xA9, entry_addr & 0xFF, 0x85, 0x05)
  a.emit(0xA9, (entry_addr >> 8) & 0xFF, 0x85, 0x06)
  a.emit(0x4C, 0x3C, 0x03)        # JMP $033C

  boot_code = a.finalize()
  if 9 + len(boot_code) > tramp_off:
    raise PackCrtError("Bank 0 boot stub overlaps trampoline at $8060")
  bank[9 : 9 + len(boot_code)] = boot_code
  bank[tramp_off : tramp_off + len(tramp)] = tramp
  bank[DIR_OFFSET : DIR_OFFSET + len(dir_bytes)] = dir_bytes
  return bank


def _build_bank1_c128_stub(c128_entry: dict, dir_bytes: bytes) -> bytearray:
  """Build Bank 1 (8 KiB): Native C128 External Function ROM ('CBM' at $8007)."""
  bank = bytearray([0xFF] * BANK_SIZE)
  tramp = _build_trampoline_033c()
  tramp_off = 0x0060

  # C128 External Function ROM header:
  #   $8000: JMP $800A (cold)
  #   $8003: JMP $800A (warm)
  #   $8006: $01 (autostart ID)
  #   $8007..$8009: "CBM"
  bank[0:3] = bytes([0x4C, 0x0A, 0x80])
  bank[3:6] = bytes([0x4C, 0x0A, 0x80])
  bank[6] = 0x01
  bank[7:10] = b"CBM"

  a = MiniAsm6502(0x800A)
  a.emit(0x78)                    # SEI
  a.emit(0xD8)                    # CLD
  a.emit(0xA9, 0x01)              # Enable C128 2 MHz FAST mode ($D030=1)
  a.emit(0x8D, 0x30, 0xD0)
  a.emit(0xA2, len(tramp) - 1)
  a.label("cp")
  a.emit(0xBD, tramp_off & 0xFF, 0x80)
  a.emit(0x9D, 0x3C, 0x03)
  a.emit(0xCA)
  a.branch(0x10, "cp")

  load_addr = c128_entry["load_addr"]
  plen = c128_entry["payload_len"]
  entry_addr = c128_entry["entry_addr"]
  start_bank = c128_entry["start_bank"]

  a.emit(0xA9, load_addr & 0xFF, 0x85, 0xFB)
  a.emit(0xA9, (load_addr >> 8) & 0xFF, 0x85, 0xFC)
  a.emit(0xA9, 0x00, 0x85, 0xFD)
  a.emit(0xA9, 0x80, 0x85, 0xFE)
  a.emit(0xA9, start_bank & 0x7F, 0x85, 0x02)
  a.emit(0xA9, plen & 0xFF, 0x85, 0x03)
  a.emit(0xA9, (plen >> 8) & 0xFF, 0x85, 0x04)
  a.emit(0xA9, entry_addr & 0xFF, 0x85, 0x05)
  a.emit(0xA9, (entry_addr >> 8) & 0xFF, 0x85, 0x06)
  a.emit(0x4C, 0x3C, 0x03)        # JMP $033C

  boot_code = a.finalize()
  if 10 + len(boot_code) > tramp_off:
    raise PackCrtError("Bank 1 C128 stub overlaps trampoline at $8060")
  bank[10 : 10 + len(boot_code)] = boot_code
  bank[tramp_off : tramp_off + len(tramp)] = tramp
  bank[DIR_OFFSET : DIR_OFFSET + len(dir_bytes)] = dir_bytes
  return bank


def encode_directory(entries: List[dict]) -> bytes:
  """Encode 'BSDI' ROM directory header + fixed 24-byte entries."""
  out = bytearray()
  out.extend(b"BSDI")
  out.append(1)  # format version
  out.append(len(entries) & 0xFF)
  out.extend(b"\x00\x00")
  for e in entries:
    name_b = e["name"].encode("ascii")[:14].ljust(14, b"\x00")
    out.extend(name_b)
    out.append(e["start_bank"] & 0x7F)
    out.append(e["flags"] & 0xFF)
    out.extend(struct.pack("<HHH", e["load_addr"], e["payload_len"], e["entry_addr"]))
    out.extend(b"\x00\x00")
  return bytes(out)


def extract_directory(bank0: bytes) -> List[dict]:
  """Decode 'BSDI' ROM directory from Bank 0 or Bank 1 bytes."""
  if bank0[DIR_OFFSET : DIR_OFFSET + 4] != b"BSDI":
    raise PackCrtError("Missing BSDI directory magic at $8100")
  count = bank0[DIR_OFFSET + 5]
  entries: List[dict] = []
  pos = DIR_OFFSET + 8
  for _ in range(count):
    name = bank0[pos : pos + 14].split(b"\x00", 1)[0].decode("ascii")
    start_bank = bank0[pos + 14]
    flags = bank0[pos + 15]
    load_addr, payload_len, entry_addr = struct.unpack_from("<HHH", bank0, pos + 16)
    entries.append({
        "name": name,
        "start_bank": start_bank,
        "flags": flags,
        "load_addr": load_addr,
        "payload_len": payload_len,
        "entry_addr": entry_addr,
    })
    pos += DIR_ENTRY_SIZE
  return entries


def build_magic_desk_crt(input_dir: Path, title: str = "BREADSURF 64/128 1MB") -> bytes:
  """Assemble a full 1 MiB (128 x 8 KiB) Magic Desk Type 19 dual-boot CRT image."""
  banks: List[bytearray] = [bytearray([0xFF] * BANK_SIZE) for _ in range(NUM_BANKS)]
  entries: List[dict] = []
  c64_default: dict | None = None
  c128_default: dict | None = None

  for fname, dname, start_bank, max_banks, is_prg in BANK_MAP:
    fpath = input_dir / fname
    if not fpath.is_file():
      continue
    raw = fpath.read_bytes()
    max_bytes = max_banks * BANK_SIZE
    if is_prg:
      load_addr, entry_addr, payload = parse_prg_header(raw, fname)
      flags = 0x01
    else:
      load_addr, entry_addr, payload = 0x6800, 0x6800, raw
      flags = 0x02

    if len(payload) > max_bytes:
      raise PackCrtError(
          f"{fname} payload ({len(payload)} B) exceeds {max_banks} bank(s) ({max_bytes} B)"
      )

    # Copy payload linearly across contiguous 8 KiB banks
    for idx in range(0, len(payload), BANK_SIZE):
      b_idx = start_bank + (idx // BANK_SIZE)
      chunk = payload[idx : idx + BANK_SIZE]
      banks[b_idx][: len(chunk)] = chunk

    rec = {
        "name": dname,
        "start_bank": start_bank,
        "flags": flags,
        "load_addr": load_addr,
        "payload_len": len(payload),
        "entry_addr": entry_addr,
    }
    entries.append(rec)
    if dname == "BREADSURF":
      c64_default = rec
    elif dname == "BREADSURF128":
      c128_default = rec

  if c64_default is None:
    raise PackCrtError(f"Missing required breadsurf.prg in {input_dir}")
  if c128_default is None:
    c128_default = c64_default

  dir_bytes = encode_directory(entries)
  banks[0] = _build_bank0_c64_stub(c64_default, dir_bytes)
  banks[1] = _build_bank1_c128_stub(c128_default, dir_bytes)

  # Assemble 64-byte VICE CRT header + 128 x (16-byte CHIP + 8192-byte ROM)
  hdr = bytearray(64)
  hdr[0:16] = b"C64 CARTRIDGE   "
  struct.pack_into(">IHH", hdr, 16, 64, 0x0100, CRT_TYPE_MAGIC_DESK)
  hdr[24] = 0  # EXROM = 0 (C64 8K mode on Bank 0)
  hdr[25] = 1  # GAME = 1
  title_b = title.encode("ascii")[:32]
  hdr[32 : 32 + len(title_b)] = title_b

  out = bytearray(hdr)
  for bank_idx, bdata in enumerate(banks):
    chip = bytearray(16)
    chip[0:4] = b"CHIP"
    struct.pack_into(">IHHHH", chip, 4, 16 + BANK_SIZE, 0, bank_idx, 0x8000, BANK_SIZE)
    out.extend(chip)
    out.extend(bdata)
  return bytes(out)


def main() -> int:
  parser = argparse.ArgumentParser(description="Pack BreadSurf 64/128 1 MiB Magic Desk CRT")
  parser.add_argument("--input-dir", type=Path, required=True, help="Directory containing .prg/.ovl files")
  parser.add_argument("--output", type=Path, required=True, help="Output breadsurf.crt path")
  args = parser.parse_args()

  crt_bytes = build_magic_desk_crt(args.input_dir)
  args.output.parent.mkdir(parents=True, exist_ok=True)
  args.output.write_bytes(crt_bytes)
  print(f"Wrote {args.output} ({len(crt_bytes)} bytes, 128 x 8 KiB Magic Desk Type 19)")
  return 0


if __name__ == "__main__":
  raise SystemExit(main())
