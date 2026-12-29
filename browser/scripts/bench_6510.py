#!/usr/bin/env python3
# BreadSurf 64 - Standalone C64/C128/GEOS Tabbed Network Browser
#
# Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""Reproducible size & budget benchmark harness for BreadSurf 64 6510 builds.

Usage:
  python3 scripts/bench_6510.py                     # Print current metrics
  python3 scripts/bench_6510.py --save base.json    # Save baseline snapshot
  python3 scripts/bench_6510.py --compare base.json # Print Markdown delta table
"""

import argparse
import json
import pathlib
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"

TARGETS = [
    ("breadsurf.prg",   46079, 65530, "breadsurf.prg.elf"),
    ("breadsurf80.prg", 45056, 50432, "breadsurf80.prg.elf"),
    ("dhcp.prg",        16384, None,  "dhcp.prg.elf"),
    ("web.ovl",          8192, None,  None),
    ("cookies.ovl",      1532, None,  None),
]


def find_llvm_tool(name: str):
    p = shutil.which(name)
    if p:
        return p
    local = pathlib.Path.home() / ".local" / "llvm-mos" / "bin" / name
    return str(local) if local.exists() else None


def read_noinit_end(elf_path: pathlib.Path):
    llvm_size = find_llvm_tool("llvm-size")
    if not llvm_size or not elf_path.exists():
        return None
    out = subprocess.check_output([llvm_size, "-A", str(elf_path)], text=True)
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[0] == ".noinit":
            return int(parts[1]) + int(parts[2])
    return None


def collect_metrics():
    data = {}
    for fname, cap, noinit_cap, elf_name in TARGETS:
        p = BUILD / fname
        size = p.stat().st_size if p.exists() else None
        noinit = read_noinit_end(BUILD / elf_name) if elf_name else None
        data[fname] = {
            "size": size,
            "budget": cap,
            "free": (cap - size) if size is not None else None,
            "noinit_end": noinit,
            "noinit_budget": noinit_cap,
            "noinit_free": (noinit_cap - noinit) if (noinit is not None and noinit_cap) else None,
        }
    return data


def print_table(cur, base=None):
    if base is None:
        print("| Artifact | Size (B) | Budget (B) | Free (B) | `.noinit` Free |")
        print("| :--- | ---: | ---: | ---: | ---: |")
        for fname, _, _, _ in TARGETS:
            m = cur[fname]
            sz = f"{m['size']:,}" if m["size"] is not None else "—"
            fr = f"{m['free']:+,}" if m["free"] is not None else "—"
            nf = f"{m['noinit_free']:+,}" if m["noinit_free"] is not None else "—"
            print(f"| `{fname}` | {sz} | {m['budget']:,} | {fr} | {nf} |")
        return

    print("| Artifact | Baseline (B) | After (B) | Delta (B) | Free (B) | `.noinit` Delta |")
    print("| :--- | ---: | ---: | ---: | ---: | ---: |")
    for fname, _, _, _ in TARGETS:
        m = cur[fname]
        b = base.get(fname, {})
        bsz = b.get("size")
        csz = m["size"]
        delta = (csz - bsz) if (bsz is not None and csz is not None) else None
        nd = (
            (m["noinit_end"] - b.get("noinit_end"))
            if (m["noinit_end"] is not None and b.get("noinit_end") is not None)
            else None
        )
        free_val = m["free"]
        d_str = f"{delta:+d}" if delta is not None else "—"
        f_str = f"{free_val:+d}" if free_val is not None else "—"
        n_str = f"{nd:+d}" if nd is not None else "—"
        print(
            f"| `{fname}` | {bsz if bsz is not None else '—'} | "
            f"{csz if csz is not None else '—'} | "
            f"{d_str} | {f_str} | {n_str} |"
        )


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--save", help="Save current metrics JSON to path")
    ap.add_argument("--compare", help="Compare current metrics against baseline JSON")
    args = ap.parse_args()

    cur = collect_metrics()
    if args.save:
        pathlib.Path(args.save).write_text(json.dumps(cur, indent=2) + "\n")
        print(f"Saved baseline to {args.save}")
        print_table(cur)
        return 0
    if args.compare:
        base = json.loads(pathlib.Path(args.compare).read_text())
        print_table(cur, base)
        return 0
    print_table(cur)
    return 0


if __name__ == "__main__":
    sys.exit(main())
