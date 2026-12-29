# BreadSurf 64 — Web-First Multi-Binary Strategy & Measured 6510 Optimization Policy

This document codifies BreadSurf's architectural priorities and the mandatory benchmark-before-keeping discipline for all 6510 / assembly optimizations across C64 (40-col & 80-col), C128 (`BREADSURF128`), and GEOS targets.

---

## 1. Web-First Multi-Binary Strategy

### 1.1 Resident Priority Hierarchy

Because a 64 KiB Commodore 64 has a hard ~45 KiB resident PRG ceiling, **rich web browsing is always the #1 resident priority**:

1. **Tier 1 — Resident Web Core (Always Highest Priority):**
   - Non-blocking cooperative ARP/IPv4/DNS/TCP/HTTP/HTTPS fetch state machine (`[STOP]` / `RUN/STOP` + animated hourglass).
   - HTML4/5 & inline rich-text rendering (`RetroNetProxy` wire contract, CIELAB contrast guard, links, visited links, Back/Forward history, images).
   - 1351 mouse, right-click context menu, smooth/horizontal scrolling, and REU/GeoRAM page cache.
2. **Tier 2 — Swappable `"BSOV"` Overlays (Loaded on Demand or REU-Resident):**
   - `COOKIES.OVL` (`$D000–$D5EF` under I/O, adjacent to `$D600–$D7FF` vault) and `WEB.OVL` (`$6800–$87FF` extended CSS/image validators).
   - User-selectable via `BREADSURF.CFG` (`module_flags`, `cache_overlay_split`) so RAM-constrained setups keep full web fidelity.
3. **Tier 3 — Separate Chain-Loaded Binaries on `breadsurf.d81`:**
   - Setup & DHCP: `DHCP.PRG` (Boot, DHCPv4 & interactive `F1`/`S` Setup UI — 0 B resident cost).
   - Companion legacy protocols: `TELNET` (already stripped from `BREADSURF80` via `-DBREADSURF_NO_TELNET`), `GOPHER`, `FTP`, `XFER`.
   - Hardware-specialized editions: `BREADSURF` (40-col Text), `BREADSURF80` (80-col VIC-II Bank 3 Hi-Res), `BREADSURF128` (native C128 2 MHz + 8563 VDC).
   - All chain-loaded binaries share session/network/module state seamlessly via `BREADSURF.CFG` + `$0390` handoff + `$CE00`/`$033C` chain-load trampoline.

### 1.2 Target Budget Matrix

| Target | Tightest Binding Budget | Optimization Priority |
| :--- | :--- | :--- |
| **Unexpanded Stock 64K (`40c` / `80c`)** | Low RAM (`<= 46,079 B` / `<= 45,056 B`) & `.noinit` (`<= $C500` on 80c) | **Code size (`-Oz -flto`) first**, speed second |
| **C64 + REU / GeoRAM (`40c` / `80c`)** | Resident PRG ceiling (same as 64K); extmem is abundant | **Code size in main RAM**, offload cold modules to `"BSOV"` / REU |
| **C128 VDC `BOOT` (`BREADSURF128`, 2 MHz)** | 128 KiB dual-bank RAM + 16/64 KiB VDC VRAM (`~16 KiB+` free in Bank 0) | **Throughput & UX first** (2 MHz CPU, VDC blitter, Bank 1 L1 cache) |
| **Split `DHCP.PRG` & On-Demand `SETUP.PRG` (Unloaded on Chain-Load)** | Soft target **`<= 16,384 B` each** *(physically ~38 KiB RAM available below `$C800`)* | **Split by responsibility:** keep `DHCP.PRG` (`~10–12 KiB`) lean for fast stock-1541 cold boots (`~400 B/s`) and load `SETUP.PRG` (`<= 16 KiB`, granular feature toggles + live budget checker) **only on first boot or on demand (`F1`/`S`)**; fits cleanly in Banks `22–23` (`16 KiB`) of the M7 Magic Desk (`CRT Type 19`) cartridge. |

---

## 2. Measured 6510 Optimization Protocol

Before writing or keeping **any** 6510 C-level or `.S` assembly optimization (consulting `vendored/c64bridge-skills/assembly-program-references/c-to-6510.md`):

1. **Capture Baseline:** Run `python3 breadsurf/browser/scripts/bench_6510.py --save /tmp/bs_base.json` after a clean build.
2. **Add / Verify Unit Tests First (TDD):** Ensure edge cases are locked down in `make -C breadsurf/browser test` before changing hot code.
3. **Measure One Candidate at a Time:** Rebuild `breadsurf.prg`, `breadsurf80.prg`, and `dhcp.prg` and run `python3 breadsurf/browser/scripts/bench_6510.py --compare /tmp/bs_base.json`.
4. **Verify-or-Revert Invariant:**
   - **KEEP** only if the change produces a **measured improvement** against the target's binding budget (bytes saved and/or cycles saved without regressing a tight PRG/stack budget) and passes all host + live C64 integration tests.
   - **REVERT immediately** if it yields `0 B` gain or regresses a binding budget — and record the measurement below so future sessions do not repeat failed hypotheses.

---

## 3. Recorded 6510 Optimization Benchmarks

Baseline captured on `breadsurf/browser` (with in-flight M6 VDC sources): `breadsurf.prg` `46,010 B` (`+69 B` free), `breadsurf80.prg` `45,123 B` (`-67 B` over budget), `dhcp.prg` `16,343 B` (`+41 B` free).

| # | Candidate | `breadsurf.prg` Delta | `breadsurf80.prg` Delta | `dhcp.prg` Delta | Verdict & Root Cause |
| :--- | :--- | ---: | ---: | ---: | :--- |
| 1 | Opaque `.S` `bs_asm_csum_acc` replacing C `csum_acc` (`net_ip.c` + `c64_hot.S`) | overflow (`+75 B` over `$BBFF`) | `+173 B` | `+24 B` | **REVERTED** — Opaque external ASM call prevented LLVM LTO register allocation across call sites, causing caller-saved `__rc2..__rc19` spills that outweighed ASM loop savings. |
| 2 | Pure-C 16-bit end-around-carry `csum_acc16` (`BS_NET_NOINLINE_CSUM`, eliminating `uint32_t` + `csum_fold`) | `-68 B` | `-68 B` | `-47 B` | **KEPT** — Eliminates 32-bit software math & fold loop on every IPv4/UDP/TCP/DNS packet while preserving full LLVM LTO visibility; brings `breadsurf80.prg` back under budget. |
| 3 | Shift-add `((val << 3) + (val << 1))` replacing `val * 10u` in `bs_net_parse_ipv4` | `0 B` | `0 B` | `0 B` | **REVERTED** — `llvm-mos -Oz` already lowers `* 10u` to shift-add automatically; no gain over readable C. |
| 4 | Add `BS_NET_NOINLINE` to `get_be16` / `get_be32` | `+120 B` | `+98 B` | `+17 B` | **REVERTED** — Inlining 2-byte `get_be16` into constant `g_rx_buf + off` emits direct `LDA abs` (smaller and faster than setting up pointer args + `JSR`). |
| 5 | Remove `BS_NET_NOINLINE` from `put_be16` & `put_be32` (`net_ip.c`) | `-239 B` | `-219 B` | `-83 B` | **KEPT** — Call sites write to fixed `g_tx_buf + const`; direct `STA abs` instructions are both smaller and faster than pointer setup + `JSR`/`RTS`. |
| 6 | Replace `while (vcode >= 100/10)` in `bs_http_parser_finish` with `bs_ui_append_u16` (`web_client.c`) | `-646 B` | `-603 B` | `0 B` | **KEPT** — Eliminated LLVM loop-idiom calls to `__udivhi3` (`196 B`) and `__udivmodhi4` (`248 B`) plus call setup in both 40c and 80c. |
| 7 | Unify `parser_process_tag` `strcmp`/`in_tag_list` chains into single `lookup_char_map` dispatch (`web_client.c`) | `-733 B` | `-732 B` | `0 B` | **KEPT** — Deleted `in_tag_list` (`124 B`) and 10+ `strcmp` call sites; funded the full Phase 3 rich-text parser with net savings. |
| 8 | Add `BS_NOINLINE` to `bs_style_resolve_fg` & `bs_hires_safe_attr` (`web_client.c`, `hires_gfx.c`, `c64_hires_ui.c`) | `-41 B` | `-272 B` | `0 B` | **KEPT** — Prevented LTO from duplicating the LUT lookup and contrast guard across multiple inline call sites. |
| 9 | Extract shared `step_axis_px(uint16_t *coarse, ...)` in `hires_gfx.c` | `0 B` | `+27 B` | `0 B` | **REVERTED** — Pointer indirection on `uint16_t *coarse` + `uint8_t -> uint16_t` widening in `bs_scroll_step_x` cost more on 6510 than two compact loops. |
| 10 | Unify `draw80` into `draw80_styled` (`c64_hires_ui.c`), remove `put_cell` (`c64_ui.c`), parallel `uint8_t` scheme arrays (`url.c`) | `-118 B` | `-421 B` | `0 B` | **KEPT** — Eliminated duplicate 80c blitter & `bs_asm_hires_blit_pair` + 40c `put_cell`; brought both PRGs cleanly under budget with `320 B` `style_palette.c` + full Phase 3/4 rich-text renderers linked. |

**Final Measured Sizes (With Full Phase 3 & Phase 4 Rich-Text Styling + `320 B` CIELAB LUT Linked):**

- `breadsurf.prg` (40-col): **`46,018 / 46,079 B`** (`+61 B` free; `.noinit` `64,904 / 65,530` = `+626 B` free)
- `breadsurf80.prg` (80-col): **`45,031 / 45,056 B`** (`+25 B` free; `.noinit` `50,396 / 50,432` = `+36 B` free)
- `dhcp.prg`: **`16,213 / 16,384 B`** (`+171 B` free)
- `web.ovl`: **`3,224 / 8,192 B`** (`+4,968 B` free)
- `cookies.ovl`: **`1,296 / 1,532 B`** (`+236 B` free)
