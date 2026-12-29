#!/usr/bin/env python3
"""Unit & abuse-case tests for BreadSurf 1571 (.d71) and 1541 3-disk .d64 zip."""

import os
import struct
import sys
import tempfile
import unittest
import zipfile

SCRIPTS_DIR = os.path.abspath(
    os.path.join(os.path.dirname(__file__), "..", "scripts")
)
BUILD_DIR = os.path.abspath(
    os.path.join(os.path.dirname(__file__), "..", "build")
)
sys.path.insert(0, SCRIPTS_DIR)

import write_c128_boot_sector as c128boot  # noqa: E402

D64_SIZE = 683 * 256  # 174,848 bytes (standard 35-track 1541)
D71_SIZE = 2 * 683 * 256  # 349,696 bytes (standard 70-track 1571)
D64_BAM_OFFSET = 357 * 256  # Track 18 Sector 0 (17 tracks * 21 sectors)

DISK_C64_40 = "breadsurf-c64-40.d64"
DISK_C64_80 = "breadsurf-c64-80.d64"
DISK_C128_GEOS = "breadsurf-c128-geos.d64"

ALL_OVERLAYS = {
    "WEB.OVL",
    "COOKIES.OVL",
    "GOPHER.OVL",
    "IRC.OVL",
    "FEED.OVL",
    "CSS.OVL",
    "JS.OVL",
    "NTP.OVL",
}
SHARED_TOOLS = {"LAUNCHER", "DHCP", "SETUP", "PROTOCOLS"}


def parse_cbm_1541_or_1571(img: bytes):
    """Parse 1541/1571 BAM label, disk ID, free blocks, and directory entries."""
    is_d71 = len(img) == D71_SIZE
    assert len(img) in (D64_SIZE, D71_SIZE), f"Unexpected disk size: {len(img)}"
    bam = img[D64_BAM_OFFSET : D64_BAM_OFFSET + 256]

    raw_label = bam[0x90:0xA0]
    label = (
        bytes(b for b in raw_label if b != 0xA0)
        .decode("ascii", errors="replace")
        .strip()
    )
    disk_id = bam[0xA2:0xA4].decode("ascii", errors="replace")

    # Side 1 free blocks (tracks 1..35 excluding track 18)
    free_blocks = 0
    for trk in range(1, 36):
        if trk == 18:
            continue
        free_blocks += bam[4 + (trk - 1) * 4]
    # Side 2 free blocks on 1571 (tracks 36..70, stored at T18S0 $DD..$FF, excl. track 53)
    if is_d71:
        for trk in range(36, 71):
            if trk == 53:
                continue
            free_blocks += bam[0xDD + (trk - 36)]

    files = {}
    t, s = bam[0], bam[1]
    seen = set()
    while t != 0 and (t, s) not in seen:
        seen.add((t, s))
        assert t == 18 and 0 <= s < 19, f"Unexpected dir link T{t}S{s}"
        off = D64_BAM_OFFSET + s * 256
        sec = img[off : off + 256]
        for slot in range(8):
            ent = sec[slot * 32 : (slot + 1) * 32]
            ftype = ent[2]
            if (ftype & 0x80) == 0:
                continue
            raw_name = ent[5:21]
            name = raw_name.split(b"\xa0", 1)[0].decode("ascii", errors="replace")
            blocks = struct.unpack_from("<H", ent, 30)[0]
            files[name.upper()] = blocks
        t, s = sec[0], sec[1]

    return label.upper(), disk_id.upper(), free_blocks, files


class TestD64AndD71BootSectorInjection(unittest.TestCase):
    def _make_blank_image(self, size: int) -> bytearray:
        img = bytearray(size)
        bam = D64_BAM_OFFSET
        img[bam + 0] = 18
        img[bam + 1] = 1
        img[bam + 2] = 0x41
        img[bam + 4] = 21
        img[bam + 5] = 0xFF
        img[bam + 6] = 0xFF
        img[bam + 7] = 0x1F
        return img

    def test_inject_d64_boot_sector_reserves_t1s0_and_writes_cbm_header(self):
        prg128 = os.path.join(BUILD_DIR, "breadsurf128.prg")
        self.assertTrue(os.path.isfile(prg128), f"Missing {prg128}")
        with tempfile.TemporaryDirectory() as tmp:
            d64_path = os.path.join(tmp, "test.d64")
            with open(d64_path, "wb") as f:
                f.write(self._make_blank_image(D64_SIZE))

            c128boot.inject_d64_boot_sector(d64_path, prg128)
            with open(d64_path, "rb") as f:
                out = f.read()
            self.assertEqual(out[0:3], b"CBM")
            self.assertIn(b"BREADSURF128", out[0:256])
            self.assertEqual(out[D64_BAM_OFFSET + 4], 20)
            self.assertEqual(out[D64_BAM_OFFSET + 5] & 0x01, 0)

    def test_inject_d71_boot_sector_reserves_t1s0_and_writes_cbm_header(self):
        prg128 = os.path.join(BUILD_DIR, "breadsurf128.prg")
        with tempfile.TemporaryDirectory() as tmp:
            d71_path = os.path.join(tmp, "test.d71")
            with open(d71_path, "wb") as f:
                f.write(self._make_blank_image(D71_SIZE))

            c128boot.inject_d71_boot_sector(d71_path, prg128)
            with open(d71_path, "rb") as f:
                out = f.read()
            self.assertEqual(out[0:3], b"CBM")
            self.assertIn(b"BREADSURF128", out[0:256])
            self.assertEqual(out[D64_BAM_OFFSET + 4], 20)
            self.assertEqual(out[D64_BAM_OFFSET + 5] & 0x01, 0)

    def test_inject_d64_and_d71_reject_clobbering_allocated_non_cbm_t1s0(self):
        prg128 = os.path.join(BUILD_DIR, "breadsurf128.prg")
        with tempfile.TemporaryDirectory() as tmp:
            for ext, sz, fn in (
                (".d64", D64_SIZE, c128boot.inject_d64_boot_sector),
                (".d71", D71_SIZE, c128boot.inject_d71_boot_sector),
            ):
                p = os.path.join(tmp, f"busy{ext}")
                img = self._make_blank_image(sz)
                img[D64_BAM_OFFSET + 4] = 20
                img[D64_BAM_OFFSET + 5] &= 0xFE
                img[0:3] = b"XYZ"
                with open(p, "wb") as f:
                    f.write(img)
                with self.assertRaises(RuntimeError):
                    fn(p, prg128)

    def test_inject_d64_and_d71_reject_wrong_image_size(self):
        prg128 = os.path.join(BUILD_DIR, "breadsurf128.prg")
        with tempfile.TemporaryDirectory() as tmp:
            bad = os.path.join(tmp, "truncated.img")
            with open(bad, "wb") as f:
                f.write(b"\x00" * 1024)
            with self.assertRaises(ValueError):
                c128boot.inject_d64_boot_sector(bad, prg128)
            with self.assertRaises(ValueError):
                c128boot.inject_d71_boot_sector(bad, prg128)


class TestBreadSurfD71AndD64ZipRelease(unittest.TestCase):
    def test_d71_single_disk_holds_all_16_files_and_c128_boot(self):
        d71_path = os.path.join(BUILD_DIR, "breadsurf.d71")
        self.assertTrue(os.path.isfile(d71_path), f"Missing {d71_path}")
        with open(d71_path, "rb") as f:
            img = f.read()
        label, disk_id, free_blocks, files = parse_cbm_1541_or_1571(img)
        self.assertEqual(label, "BREADSURF 64")
        self.assertEqual(disk_id, "BS")
        self.assertGreaterEqual(free_blocks, 400, f"D71 free too low: {free_blocks}")
        self.assertEqual(img[0:3], b"CBM", "D71 missing native C128 BOOT sector")
        self.assertEqual(img[D64_BAM_OFFSET + 5] & 0x01, 0)
        expected_all = (
            {"BREADSURF", "BREADSURF80", "BREADSURF128", "BREADSURF.CVT"}
            | SHARED_TOOLS
            | ALL_OVERLAYS
        )
        self.assertTrue(
            expected_all.issubset(files.keys()),
            f"D71 missing: {expected_all - set(files.keys())}",
        )

    def test_d64_zip_has_three_zero_swap_platform_disks(self):
        zip_path = os.path.join(BUILD_DIR, "breadsurf-d64.zip")
        self.assertTrue(os.path.isfile(zip_path), f"Missing {zip_path}")

        with zipfile.ZipFile(zip_path, "r") as zf:
            names = zf.namelist()
            self.assertEqual(names, [DISK_C64_40, DISK_C64_80, DISK_C128_GEOS])
            for info in zf.infolist():
                # Abuse-case check: strictly flat, no traversal, no symlinks
                self.assertNotIn("/", info.filename)
                self.assertNotIn("\\", info.filename)
                self.assertNotIn("..", info.filename)
                mode = (info.external_attr >> 16) & 0o170000
                self.assertNotEqual(mode, 0o120000, "Symlink entry forbidden")
                self.assertEqual(info.file_size, D64_SIZE)

            d40 = zf.read(DISK_C64_40)
            d80 = zf.read(DISK_C64_80)
            d128 = zf.read(DISK_C128_GEOS)

        # Disk 1: C64 40-col self-contained
        lbl40, id40, free40, files40 = parse_cbm_1541_or_1571(d40)
        self.assertEqual(lbl40, "BREADSURF 64-40")
        self.assertEqual(id40, "40")
        self.assertGreaterEqual(free40, 150, f"C64-40 free too low: {free40}")
        exp40 = {"BREADSURF"} | SHARED_TOOLS | ALL_OVERLAYS
        self.assertTrue(exp40.issubset(files40.keys()), f"C64-40 missing: {exp40 - set(files40.keys())}")

        # Disk 2: C64 80-col self-contained
        lbl80, id80, free80, files80 = parse_cbm_1541_or_1571(d80)
        self.assertEqual(lbl80, "BREADSURF 64-80")
        self.assertEqual(id80, "80")
        self.assertGreaterEqual(free80, 150, f"C64-80 free too low: {free80}")
        exp80 = {"BREADSURF80"} | SHARED_TOOLS | ALL_OVERLAYS
        self.assertTrue(exp80.issubset(files80.keys()), f"C64-80 missing: {exp80 - set(files80.keys())}")

        # Disk 3: C128 VDC auto-boot + GEOS self-contained
        lbl128, id128, free128, files128 = parse_cbm_1541_or_1571(d128)
        self.assertEqual(lbl128, "BREADSURF 128")
        self.assertEqual(id128, "28")
        self.assertGreaterEqual(free128, 130, f"C128 free too low: {free128}")
        self.assertEqual(d128[0:3], b"CBM", "C128 disk missing native BOOT sector")
        self.assertEqual(d128[D64_BAM_OFFSET + 5] & 0x01, 0)
        exp128 = {"BREADSURF128", "BREADSURF.CVT"} | SHARED_TOOLS | ALL_OVERLAYS
        self.assertTrue(exp128.issubset(files128.keys()), f"C128 missing: {exp128 - set(files128.keys())}")


if __name__ == "__main__":
    unittest.main()
