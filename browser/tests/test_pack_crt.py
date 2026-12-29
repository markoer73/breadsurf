"""Abuse-case-first unit tests for pack_crt.py (1 MiB Magic Desk Type 19 dual-boot CRT)."""

from pathlib import Path
import struct
import sys
import tempfile
import unittest

SCRIPTS_DIR = Path(__file__).resolve().parents[1] / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
  sys.path.insert(0, str(SCRIPTS_DIR))


def _make_fake_prg(load_addr: int, sys_addr: int, body_len: int, fill: int) -> bytes:
  sys_str = str(sys_addr).encode("ascii")
  hdr = struct.pack("<HHH", load_addr, load_addr + 10, 2026) + b"\x9e" + sys_str + b"\x00\x00\x00"
  body = bytes([(fill + i) & 0xFF for i in range(body_len)])
  return hdr + body


class TestPackCrt(unittest.TestCase):
  def test_builds_spec_compliant_1mib_dual_boot_magic_desk_crt(self):
    from pack_crt import PackCrtError, build_magic_desk_crt, extract_directory

    with tempfile.TemporaryDirectory() as td:
      d = Path(td)
      # Build multi-bank PRGs (> 8 KiB each) + BSOV overlay
      prg40 = _make_fake_prg(0x0801, 0x0827, 18000, 0x11)
      prg80 = _make_fake_prg(0x0801, 0x0839, 17000, 0x22)
      prg128 = _make_fake_prg(0x0801, 0x0832, 20000, 0x33)
      dhcp = _make_fake_prg(0x0801, 0x0831, 9000, 0x44)
      setup = _make_fake_prg(0x0801, 0x0825, 8500, 0x55)
      web_ovl = b"BSOV\x00\x00\x10\x00\x00\x00\x00\x68" + (b"\xEA" * 16)

      (d / "breadsurf.prg").write_bytes(prg40)
      (d / "breadsurf80.prg").write_bytes(prg80)
      (d / "breadsurf128.prg").write_bytes(prg128)
      (d / "dhcp.prg").write_bytes(dhcp)
      (d / "setup.prg").write_bytes(setup)
      (d / "web.ovl").write_bytes(web_ovl)

      crt = build_magic_desk_crt(d)

      # Exact 1 MiB Magic Desk Type 19 size: 64 + 128 * (16 + 8192) = 1,050,688 bytes
      self.assertEqual(len(crt), 64 + 128 * (16 + 8192))
      self.assertEqual(crt[0:16], b"C64 CARTRIDGE   ")
      self.assertEqual(struct.unpack_from(">I", crt, 16)[0], 64)
      self.assertEqual(struct.unpack_from(">H", crt, 22)[0], 19)  # Magic Desk Type 19
      self.assertEqual(crt[24], 0)  # EXROM=0
      self.assertEqual(crt[25], 1)  # GAME=1

      # Bank 0: C64 CBM80 signature at $8004..$8008
      b0 = crt[64 + 16 : 64 + 16 + 8192]
      self.assertEqual(b0[4:9], bytes([0xC3, 0xC2, 0xCD, 0x38, 0x30]))
      self.assertEqual(b0[0x100:0x104], b"BSDI")

      # Bank 1: Native C128 External Function ROM "CBM" at $8007..$8009, ID=1 at $8006
      b1_off = 64 + (16 + 8192) + 16
      b1 = crt[b1_off : b1_off + 8192]
      self.assertEqual(b1[0], 0x4C)  # JMP cold
      self.assertEqual(b1[3], 0x4C)  # JMP warm
      self.assertEqual(b1[6], 0x01)  # Autostart ID
      self.assertEqual(b1[7:10], b"CBM")

      # Verify directory entries & round-trip payload extraction
      entries = extract_directory(b0)
      by_name = {e["name"]: e for e in entries}
      self.assertIn("BREADSURF", by_name)
      self.assertIn("BREADSURF80", by_name)
      self.assertIn("BREADSURF128", by_name)
      self.assertIn("DHCP", by_name)
      self.assertIn("SETUP", by_name)
      self.assertIn("WEB.OVL", by_name)

      self.assertEqual(by_name["BREADSURF"]["start_bank"], 2)
      self.assertEqual(by_name["BREADSURF"]["load_addr"], 0x0801)
      self.assertEqual(by_name["BREADSURF"]["entry_addr"], 0x0827)
      self.assertEqual(by_name["BREADSURF"]["payload_len"], len(prg40) - 2)
      self.assertEqual(by_name["BREADSURF128"]["start_bank"], 14)
      self.assertEqual(by_name["BREADSURF128"]["entry_addr"], 0x0832)

      # STRIDE Abuse: oversized PRG (> 48 KiB for BREADSURF) MUST be rejected!
      (d / "breadsurf.prg").write_bytes(_make_fake_prg(0x0801, 0x0827, 50000, 0x99))
      with self.assertRaises(PackCrtError):
        build_magic_desk_crt(d)


if __name__ == "__main__":
  unittest.main()
