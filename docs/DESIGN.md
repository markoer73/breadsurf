# BreadSurf 64 & BreadSurf GEOS — Custom C64 / C128 / GEOS Tabbed Web / BBS / Gopher / FTP Browser — Implementation Design & Resource Budgets

**Product Names:** **BreadSurf 64** (`BREADSURF.PRG` / `breadsurf.d81`, `User-Agent: BreadSurf/1.0 (C64; ...)`) & companion GEOS app **BreadSurf GEOS** (`BREADSURF.CVT` / `breadsurf-geos.cvt`)
**Repository Strategy:** Standalone open-source `cc65` repository (e.g., `markoer73/breadsurf`) producing versioned, SHA-256-pinned `.d81` / `.cvt` GitHub Releases consumed & bundled by `c64ermu` (with full attribution in `THIRD_PARTY_LICENSES.md` and About & Credits)
**Status:** Parked Design Specification (OS Machine Variants Follow-Up 8 — Separate Track)
**Date:** 2026-12-22
**Targets:** Commodore 64 (PAL/NTSC), Commodore 128 (C64 + 80-col VDC), GEOS 64/128 (`cc65 -t geos-cbm`)
**License:** Clean-room Apache 2.0 shell + BSD 3-Clause Contiki `uIP`/driver derivation (zero GPL, zero copyrighted ROM dependencies; explicitly omits `WEBSERVER` and `TELNETD`)

---

## 1. Intent, Goals & Non-Goals

### Intent

Design `c64ermu`'s own modern-feeling, authentic **6502 / GEOS tabbed network browser** supporting `http://`, `https://` (header-driven via proxy), `telnet://` (PETSCII/ANSI BBSes), `gopher://`, `ftp://`, and `about:` internal tabs — built as a **genuine standalone Commodore 64/128/GEOS application** that runs equally well on real C64 hardware (with RR-Net/64NIC+/TFE/SwiftLink-SLIP + REU or GeoRAM/NeoRAM), VICE, Ultimate64, and `c64ermu`.

### Core Goals

1. **Zero Emulator Lock-In:** Never depend on `c64ermu`-proprietary I/O registers or traps. Enhanced host capabilities (HTTPS upgrade, HTML/CSS lowering, CIELAB palette/contrast mapping, `image/x-c64-koala`/`hires`/`sprite` transcoding, BBS directory refresh) operate strictly over standard HTTP headers and open pure-data MIME types so any standalone self-hosted retro proxy works identically on real hardware.
2. **Unified Multi-Tab Experience:** One REU/GeoRAM-backed tab shell hosting Web, Telnet/BBS, Gopher, FTP, Full-Screen Image, View Source, and `about:` tabs (extensible later to IRC and RSS/Bluesky/Mastodon tabs).
3. **High Visual Quality on Stock VIC-II:** Go far beyond monochrome 40-col text via **320×200 Hi-Res Bitmap Mode** (independent per-cell 4-bit FG + 4-bit BG color + proportional/80-col fonts), **raster-split Multicolor Koala bands**, **vertically multiplexed hardware sprites for inline icons/avatars/logos**, **fast 40-col Text Mode** with custom 2 KB Web/Reader charset vs. ROM PETSCII for BBSes, and **1351 2-button right-click context menus** (with `C=+Click` and `F7` keyboard parity).
4. **Strict Memory, Speed & Security Budgets:** Every protocol handler is minimal, bounded, and hardened against untrusted network servers, never auto-executes downloaded binaries, and respects Apple App Store 4+ and Certified Competition Edition isolation rules.

### Non-Goals & Parked Items

- **No 6502 TLS/SSL Cryptography:** `https://` URLs are treated identically to plain `http://` over port 80 on the 6510 side; `RetroNetProxy` performs verified host TLS and returns `X-C64ermu-Upstream-Scheme: https|http` strictly for visual address-bar/padlock feedback.
- **No Inbound Servers:** `WEBSERVER` and `TELNETD` are explicitly omitted.
- **No JavaScript / Executable Synthesis:** All downloaded `.prg`/`.d64`/`.sid`/`.koa` files are pure data saved to disk; never auto-executed.
- **Baud-Rate Render Pacing (`MAX`/`9600`/`2400`/`1200`):** Parked to be evaluated later (emulator option vs. per-Telnet-tab render throttle).

---

## 2. Architectural Approaches Considered

| Approach | Summary | Trade-offs | Verdict |
| --- | --- | --- | --- |
| **A. Monolithic Single `.prg`** | Link HTTP, Telnet, Gopher, FTP, Punter/XMODEM/YMODEM, Hi-Res proportional renderer, and BBS phonebook into one resident 6502 binary. | Exceeds ~48 KB of code + tables; impossible to fit alongside an 8 KB VIC-II Hi-Res Bitmap and 10–14 KB active tab heap in 64 KB main RAM. | **Rejected** |
| **B. Host-Bound Emulator UI** | Render browser tabs natively in C++ / Declarative MVC inside `c64ermu`. | Breaks the core requirement that this software run on real C64/C128/GEOS hardware and VICE outside `c64ermu`. | **Rejected** |
| **C. Resident Core + Swappable 8 KB Protocol Overlays + Open HTTP Proxy Negotiation** | Keep a ~24 KB resident core (VIC-II/IRQ engine, `uIP`, `extmem` REU/GeoRAM driver, Tab/UI/Mouse shell) and swap 8 KB protocol overlays (`WEB.OVL`, `TELNET.OVL`, `GOPHER.OVL`, `XFER.OVL`) from REU/GeoRAM (<1 ms) or `.d81` disk. GEOS uses native VLIR overlays. | Clean separation of protocol attack surfaces, comfortably fits in 64 KB RAM with 8 KB Hi-Res Bitmap + 14 KB working heap, scales smoothly from 64 KB stock to 16 MB REU / 4 MB GeoRAM, 100% real-hardware portable. | **Selected** |

---

## 3. 64 KiB Main RAM Memory Budget (`$0000–$FFFF`)

The C64 edition uses **VIC-II Bank 3 (`$C000–$FFFF`)** for Web/Bitmap/Image tabs and **VIC-II Bank 0 (`$0000–$3FFF`)** for zero-overhead 40-column PETSCII BBS / Reader tabs. In Bank 3, VIC-II sees pure RAM everywhere (including underneath `$D000–$DFFF` I/O and `$E000–$FFFF` KERNAL ROM), and CPU writes to `$E000–$FF3F` go straight through to bitmap RAM while KERNAL ROM stays banked in for IEC disk/printer calls.

| Address Range | Size | Owner / Contents | Notes |
| --- | --- | --- | --- |
| `$0000–$00FF` | 256 B | Zero Page | `cc65` ZP (~26 B), raster IRQ pointers, Hi-Res glyph blitter ZP, `extmem` regs |
| `$0100–$01FF` | 256 B | 6510 Hardware Stack | Bounded call depth (no recursion in HTML/protocol parsers) |
| `$0200–$03FF` | 512 B | KERNAL / IRQ Vectors & Line Buffer | Input line buffer (128 B), keyboard/mouse ring |
| `$0400–$07FF` | 1,024 B | Bank 0 Screen RAM (40-col BBS/Text) | Direct VIC-II text viewport for PETSCII BBS & fast Reader mode |
| `$0801–$67FF` | **24,575 B** | **Resident Core (`BREADSURF.PRG`)** | See Resident Core breakdown below |
| `$6800–$87FF` | **8,192 B** | **Active Protocol Overlay Window** | Swapped from REU/GeoRAM (<1 ms DMA / ~60 ms GeoRAM) or `.d81` disk |
| `$8800–$BFFF` | **14,336 B** | **Active Tab Working Heap & Buffers** | See Working Heap breakdown below |
| `$C000–$C3FF` | 1,024 B | Bank 3 Hi-Res Screen RAM | Per-8×8-cell 4-bit FG (hi nibble) + 4-bit BG (lo nibble) colors |
| `$C400–$C7FF` | 1,024 B | Bank 3 Sprite Data (16 × 64 B) | Sprite 0 cursor, Sprite 1 padlock/scrollbar, 14 inline sprite slots |
| `$C800–$CFFF` | 2,048 B | Bank 3 Custom 40-col Web Charset | Thin dividers, rounded tab corners, padlock, checkboxes, crisp ASCII |
| `$D000–$DFFF` | 4,096 B | Hardware I/O (`$D800–$DBE7` Color RAM) | `VIC-II`, `SID`, `Color RAM`, `CIA1/2`, `IO1 $DE00`, `IO2 $DF00` (4 KB RAM underneath available for 64 extra Bank 3 sprite slots if needed) |
| `$E000–$FF3F` | 8,000 B | Bank 3 320×200 Hi-Res / Koala Bitmap | Directly under KERNAL ROM; REU DMA reads/writes directly without `$01` swap |
| `$FF40–$FFFF` | 192 B | Spare / Hardware NMI-IRQ Vectors | Bank-safe IRQ/NMI stub when KERNAL banked out briefly |

### Resident Core Budget (`$0801–$67FF` — 24.0 KB Cap)

| Subsystem | Budget (Bytes) | Responsibility |
| --- | --- | --- |
| `uIP` TCP/IP Stack + DNS Resolver | 6,656 B | IPv4, ARP, ICMP, UDP/DNS, 6–8 concurrent TCP sockets (`UIP_CONNS`) |
| NIC / Serial Driver (`CS8900A` or `SLIP`) | 1,536 B | Loadable driver slot (RR-Net/64NIC+/TFE `$DE00` or SwiftLink SLIP) |
| `extmem` Driver (REU + GeoRAM/NeoRAM + Null) | 1,280 B | Unified `detect`, `read`, `write` across `$DF00` REU & `$DE00/$DFFE` GeoRAM |
| VIC-II Display, Raster IRQ & Sprite Multiplexer | 5,632 B | Hi-Res glyph blitter (4×8 & proportional), raster Koala split, sprite mux, `<blink>`/`<marquee>` |
| Tab Bar, Address Bar, 1351 2-Btn Mouse, Context Menu | 5,632 B | Tab switcher, `http`/`https`/`telnet`/`gopher`/`ftp`/`about` dispatcher, right-click/`C=+Click`/`F7` |
| `cc65` Runtime, SID SFX Engine, Overlay Loader & Tables | 3,840 B | CRT0, PETSCII/ASCII tables, C64 color map, IEC wrappers, ~400 B SID SFX/sequencer (`$D400–$D418`) |
| **Total Resident Core** | **24,576 B** | **Hard ceiling: 24.0 KB** |

### Active Tab Working Heap (`$8800–$BFFF` — 14.0 KB Cap)

| Buffer | Budget (Bytes) | Notes |
| --- | --- | --- |
| Active Document / Parsed Display List | 8,192 B | Compact binary display list (text runs, color attrs, link table, anchor offsets, image/sprite refs) |
| `uIP` Packet Buffer (`UIP_BUFSIZE`) | 1,536 B | Single MTU packet buffer (1,500 B + headers) |
| Font Bitmaps (4×8 80-col + 6×8 proportional) | 2,048 B | 96 printable ASCII glyphs × 2 weights/styles (bold synthesized via 1-px OR shift!) |
| Visited-URL Hash Ring (`256 × 4 B` FNV-1a) | 1,024 B | Mosaic/Netscape Light Blue vs. Purple visited-link tracking |
| Session Cookie / Client Storage Cache | 1,024 B | Active-origin working slice (spills/persists to disk `COOKIES.DAT` / `STORAGE.DAT` when enabled). Tiered capacity (40-col + REU >= 256 KB): 4-slot RAM working set at `$D600-$D7FF` + 12-slot REU spill in the reserved last extmem slot; `COOKIES.DAT` grows to 16 slots (2,060 B). 80-col and stock machines keep the 4-slot tier. |
| Internal Clipboard + Link/Anchor Index Scratch | 512 B | 256 B cross-tab clipboard + 256 B URL/form scratch |
| **Total Working Heap** | **14,336 B** | **Hard ceiling: 14.0 KB** |

### Swappable Protocol Overlay Modules (`$6800–$87FF` — 8.0 KB Each)

| Overlay | Est. Size | Scope |
| --- | --- | --- |
| `WEB.OVL` | ~7.5 KB | HTTP/1.0 client (`http://` + `https://` via proxy `X-C64ermu-Upstream-Scheme`), compact HTML/CSS parser, `#anchor` jump, `<meta refresh>` (≤3 hops), `<frameset>` flattening, Lynx numbered links, `<blink>`/`<marquee>` tags, View Source, Full-Screen Image viewer (`Accept:` Koala/Hi-Res/PETSCII/ASCII), HTTP `401` Basic Auth |
| `TELNET.OVL` | ~6.8 KB | RFC 854 minimal IAC negotiation, native 40-col PETSCII + 80-col ANSI/VT100 terminal (incl. `BEL` `0x07` & opt-in pure-text ANSI Music `ESC\[M`), embedded BBS Phonebook (default list + `c64ermu.online` refresh + user disk entries + opt-in SID DTMF dial-up chirp), PETSCII `.seq`/`.pet` screen capture & text session log |
| `GOPHER.OVL` | ~5.5 KB | `gopher://` (port 70) menu/text client, minimal `ftp://` (port 21 PASV-only read-only directory/file client), `about:` internal pages (`about:config`, `about:cache`, `about:bbs`, `about:c64`, `about:blank`), Web Speed Dial page |
| `XFER.OVL` | ~6.5 KB | Safe data-only Download Manager (HTTP/Gopher/FTP binary saves to Drive 8/9/SD2IEC), classic BBS Punter / XMODEM / YMODEM receive, IEC Device 4 Print (`MPS-803` / PNG virtual printer) |
| `IRC.OVL` *(Phase 3)* | ~6.0 KB | Retro IRC client tab (`irc://`) pairing with Host-Side Retro IRC Proxy |
| `FEED.OVL` *(Phase 3)* | ~5.5 KB | RSS/Atom/Bluesky/Mastodon lightweight reader tab |

---

## 4. Extended Memory (`extmem`) & Dynamic Tab / History Budget

Every tab snapshot occupies one **32 KiB Logical Slot** in extended RAM:

- `8,000 B` Hi-Res / Koala bitmap + `1,024 B` Screen RAM + `1,024 B` Color RAM + `1,024 B` Sprite data = `11,072 B`
- `12,288 B` Raw/parsed page document or Full-Screen Koala/PETSCII cache
- `8,192 B` Terminal scrollback ring (200 lines × 40 cols or 100 lines × 80 cols) / form & link state
- `1,216 B` Tab metadata (URL, title, scroll Y, protocol type, HTTP/HTTPS badge, unread flag, font/reader toggle)
- **Total per slot:** `32,768 B` (**32 KiB** — aligns cleanly to 2× 16 KB or 128× 256-byte GeoRAM pages!).

### Hardware-Aware Scaling Matrix

Effective tab cap = `min(display_width_cap, ram_tab_cap)` where `display_width_cap` is **4 tabs in 40-col** (`[1:Web][2:BBS][3:Img][+]`) and **8 tabs in 80-col / GEOS** (6–8 comfortable titles).

| Detected Hardware RAM | Total 32 KB Slots | Overlay Cache | Max Active Tabs (40c / 80c) | Shared Back/Forward History Slots | Notes |
| --- | --- | --- | --- | --- | --- |
| **Stock 64 KB (0 KB ext)** | 0 (+ opt. disk swap) | Disk (`.d81`) | **1 / 1** *(up to 2–3 w/ disk swap)* | 0 *(or disk-swapped)* | Graceful fallback; optional disk swap trades speed for extra tabs/history |
| **128 KB REU (1700)** | 4 | 1 slot (32 KB) | **2 / 2** | 1 | 2 active tabs (e.g., 1 Web + 1 BBS) + 1 Back page |
| **256 KB REU (1764)** | 8 | 1 slot (32 KB) | **4 / 4** | 3 | Full 40-col tab bar + instant Back/Forward |
| **512 KB REU (1750) / GeoRAM** | 16 | 1 slot (32 KB) | **4 / 6** | 9–11 | Comfortable multi-tab + deep history |
| **1 MB – 2 MB REU / GeoRAM** | 32–64 | 2 slots (64 KB) | **4 / 8** | 22–54 | Default `c64ermu` Contiki/C64Web (2 MB REU) — instant everything |
| **4 MB – 16 MB REU / GeoRAM** | 128–512 | 2 slots (64 KB) | **4 / 8** | 64 (capped) | Hard cap at 64 history entries to keep index table O(1) in RAM |

**GeoRAM / NeoRAM Notes:** GeoRAM maps a single 256-byte window at `$DE00–$DEFF` selected by `$DFFE` (page `0..63`) and `$DFFF` (16 KB block `0..255`). Because RR-Net / SwiftLink also commonly live at `$DE00`, the `extmem` probe checks for I/O conflict at startup and supports GeoRAM alongside SwiftLink at `$DF80` or TFE/RR-Net at `$DF00` (and documents this cleanly for real-hardware users).

### Tier 3: Optional Disk Swap & Disk-Backed Cookies / Client Storage

To keep the 14 KB main-RAM working heap lean — and allow tabs, history, cookies, and client storage to exceed REU/GeoRAM limits (or even run multi-tab on a stock 64 KB C64) at the explicit trade-off of slower I/O — `extmem` supports an optional **Tier 3 Disk Swap** on writable Drive 8/9 (1581 `.d81`, SD2IEC, CMD HD, or 1541):

- **Overflow Tab & History Swap (`SWP00.DAT..SWP07.DAT`):** When fast REU/GeoRAM slots are full, least-recently-used inactive tabs or older history snapshots can spill to disk (capped at `<= 256 KiB` total swap quota so disk space is never exhausted). Typical swap times: ~0.3 s on SD2IEC/SoftDrive, ~1.5–4 s on 1581/JiffyDOS, ~12–18 s on stock 1541 (clearly indicated by a `\[DISK SWAP\]` status badge).
- **Disk-Backed Cookies & Origin Client Storage (`COOKIES.DAT`, `STORAGE.DAT`):** Moves cookie jar (up to 64 entries, `<= 8 KiB` cap) and simple per-origin key-value client storage (`<= 16 KiB` cap) onto disk while keeping only the active origin's `<= 1 KiB` slice in main RAM.
- **Security & Read-Only Safety:**
  - Session cookies are wiped automatically on boot/exit; persistent cookies and client storage are opt-in in `about:config` with a 1-click **Clear Cookies & Storage** action.
  - Strict origin (`host` + `path`) isolation and hard per-origin + total byte quotas prevent a hostile site from filling the disk or reading another origin's data.
  - Refuses to persist `Secure`-flagged cookies when `X-C64ermu-Upstream-Scheme: http`.
  - If the active drive is write-protected (e.g. read-only bundled disk), Tier 3 degrades silently to RAM/REU-only without errors.

### Storage Speed Ranking & Optimal `-ma web` Machine Preset / CFG

1. **REU (`2 MB`–`16 MB`)** is 100× faster than any IEC disk (~1 MB/s DMA → ~22 ms/tab) and eliminates disk thrashing during normal multi-tab browsing.
2. **Writable Disk Speed Ranking (fastest → slowest):**
   - **In `c64ermu` (default SoftKernal + SoftDrive):** SoftDrive on `.d81` and `SD2IEC` (`.dnp` CMD Native Partition or sandboxed data dir) both run at host-accelerated speeds (~30–100 KB/s, `<10 ms` cookie/storage reads, `~0.2–0.3 s` 32 KB swap).
   - **On real C64 hardware / real drive ROMs:** (1) **CMD HD** (`.dnp`, 16 MB, ~12–20 KB/s JiffyDOS); (2) **SD2IEC** (`.dnp`/SD, 16 MB, ~8–12 KB/s JiffyDOS — best real-world balance of speed, capacity, and availability); (3) **1581** (`.d81`, 800 KB, ~6–10 KB/s JiffyDOS/Burst — single portable boot image); (4) **1541** (`.d64`, 170 KB, ~0.4 KB/s stock / ~3–4 KB/s JiffyDOS — fallback only).

**Recommended Optimal CFG for our custom `-ma web` preset (`content/cfg/web.cfg`):** Pairs a `16 MB` (or `2 MB` minimum) **REU** + **CS8900A RR-Net (`$DE00`)** + **SLIRP + `RetroNetProxy`** + **1351 2-button Mouse on Port 1** + **Drive 8 `.d81` system disk** (boot/overlays, safe read-only) + **Drive 9 `SD2IEC` writable `.dnp` data/swap drive** (up to 16 MB for `COOKIES.DAT`, `STORAGE.DAT`, custom BBS entries, Download Manager, PETSCII captures, and Tier-3 swap), while strictly honoring the User-Owned Machine Configuration Policy (zero forced ROM overrides — runs at full speed out of the box on SoftKernal + SoftDrive):

```json
{
  "version": "1.0",
  "timebase": "emulated",
  "steps": [
    {
      "type": "runtimeConfig",
      "machineType": "web",
      "reuSizeKb": 16384,
      "reuType": "reu",
      "ethernetCart": "rrnet",
      "netBackend": "slirp",
      "retroNetProxy": true,
      "retroProxyHttpsUpgrade": true,
      "retroProxyEmulateTags": true,
      "retroProxyImages": true,
      "retroImageMode": "petscii",
      "retroImageWidth": "auto"
    },
    {
      "type": "driveConfig",
      "deviceNumber": 9,
      "model": "sd2iec"
    },
    {
      "type": "controlPort",
      "port": 1,
      "mapping": "mouse"
    }
  ]
}
```

*(Note: `retroImageMode` acts as the fallback default for text/unmodified clients; our custom `-ma web` browser negotiates `image/x-c64-koala`, `image/x-c64-hires`, `image/x-c64-sprite`, `text/x-c64-petscii`, or `text/plain` dynamically per request via HTTP `Accept:`.)*

---

## 5. 1 MHz 6510 & VIC-II Speed / Cycle Budget

Baseline usable CPU budget per frame (after ~1,000 cycles VIC-II badlines + ~400 cycles 8-sprite DMA):

- **PAL (50.12 Hz):** `19,656` total → **~`18,200` usable CPU cycles/frame**
- **NTSC (59.83 Hz):** `17,030` total → **~`15,600` usable CPU cycles/frame**

| Per-Frame Task | PAL Cycles/Frame | % of Frame | Budget / Bound |
| --- | --- | --- | --- |
| Raster IRQs (Top Chrome split, Koala band split, Sprite mux, 1 Hz `<blink>`/`<marquee>`) | 450 – 900 | 2.5% – 5.0% | Max 4 raster splits/frame; line-locked `$D012` table |
| 1351 2-Btn Mouse (`POTX`/`POTY` + `$DC01` bit 4/0), Keyboard & SID VBlank Tick | 300 | 1.6% | Zero-jitter cursor sprite + ~50-cycle SID SFX/sequencer/ambient tick every VBlank |
| `uIP` + NIC/SLIP Poll (including background Telnet tabs) | 1,500 – 3,000 | 8.2% – 16.5% | Hard cap: max 4 inbound packets processed per frame |
| **Remaining Budget for Rendering, Scroll & Parsing** | **14,000 – 16,000** | **77% – 88%** | Never starves mouse cursor or raster stability |

### Interactive Latency Targets (1 MHz 6510)

| Operation | REU (`$DF00` DMA) | GeoRAM (`$DE00` Copy) | Stock 64 KB |
| --- | --- | --- | --- |
| **Switch Active Tab** (save + load 11 KB VRAM + 8 KB DOM) | **~22 ms** (~1 frame) | **~145 ms** (~7 frames) | N/A (1 tab) |
| **Swap 8 KB Protocol Overlay** | **~8 ms** (<1 frame) | **~60 ms** (~3 frames) | ~800 ms (1581 `.d81` load) |
| **Scroll 1 Text Row (8 px in 320×200 Hi-Res)** | **~9 ms** (<1 frame DMA) | **~35 ms** (~2 frames CPU) | **~35 ms** (~2 frames CPU) |
| **Full 80×22 Hi-Res Page Draw** (~150 cyc/glyph unrolled) | **~280 ms** (~14 frames) | **~280 ms** (~14 frames) | **~280 ms** (~14 frames) |
| **Instant Back/Forward (Cached in `extmem`)** | **~22 ms** | **~145 ms** | Re-fetch over network |
| **Full-Screen Koala Image Display (10,003 B)** | **~10 ms** (DMA) | **~75 ms** | **~120 ms** |

**VIC-II Visual & Sprite Allocation:**

- **Sprite 0:** 1351 pointer (arrow / link hand / text I-beam).
- **Sprite 1:** Top-chrome padlock/HTTPS indicator + animated C= loading throbber, multiplexed below row 2 into the right-edge **scrollbar thumb**.
- **Sprites 2–7 (6 sprites/band, vertically multiplexed):** Inline small images (`image/x-c64-sprite` — favicons, avatars, logos `<= 72×42` px) floated directly beside crisp 320×200 Hi-Res text.
- **Raster-Split Multicolor Koala Bands (`$D012` IRQ):** Full-width/large inline images (`image/x-c64-koala`, 160×200, 4 colors/cell).
- **Full-Screen Image Tab (`Accept:` negotiation):** Click or right-click any image → open in same tab (instant Back) or new tab, cycling **`\[Koala \| Hi-Res \| PETSCII \| ASCII\]`** via `Accept:` (`image/x-c64-koala`, `image/x-c64-hires`, `text/x-c64-petscii`, `text/plain`), with chrome-off 25-row fullscreen toggle and Save-to-Disk.
- **Host CIELAB Palette + WCAG Contrast Guard (`RetroNetProxy`):** Maps CSS colors to the 16-color C64 palette with automatic FG/BG contrast separation so text never vanishes against backgrounds.

### Right-Click Context Menu Implementation (1351 2-Button + `C=+Click` / `F7`)

- **Input Detection:** Once per VBlank, temporarily write `$DC00 = $FF` (deselect keyboard matrix rows so held keys never spoof mouse buttons) and sample `$DC01` bit 4 (Left) and bit 0 (Right) with rising-edge detection (`now & ~prev`). `C=+Left Click` and `F7` (anchored to the focused element) dispatch into the exact same menu handler for 1-button joystick, keyboard-only, mobile touch, and stock GEOS parity.
- **Hit-Testing:** Map `(mouse_x, mouse_y)` → `(col, row)` (`x >> 3`, `y >> 3`) against 4 zones: Row `0` (Tab bar), Row `1` (Address bar), Row `>= 2` in BBS/Telnet tab (Terminal menu), or Row `>= 2` in Web/Gopher/FTP tab scanned against a compact **Visible Hit-Box Table** (≤32 visible links/images × 8 B = 256 B) for Image, Link, or Page background menus.
- **Under-Save, Draw & `<0.1 ms` Hover Highlight:** Fixed width `18` cells (`144 px`), height `N + 2` rows, clamped to screen edges. Before drawing, save only the covered patch (**252 B** in 40-col Text mode; **1,134 B** = `1,008 B` bitmap + `126 B` Screen RAM in Hi-Res Bitmap mode) into a 1.2 KB scratch buffer and hide inline Sprites `2–7` (keeping Sprite 0 pointer on top). Moving the highlight between rows updates **only 18 bytes of Screen RAM color nibbles** (zero bitmap redraw). Dismissing restores the patch in ~1 ms (REU) / ~5 ms (CPU) with zero full-page redraw. GEOS builds reuse GEOS KERNAL's native `DoMenu` under-save API triggered by `$DC01` bit 0 / `C=+Click`.

### Vertical & Horizontal Scrolling Architecture (Single Unified Binary)

Both **Standard** and **Smooth** scrolling live inside **one unified `BREADSURF.PRG`** (~500 B extra code inside the 5.6 KB VIC-II/IRQ budget — avoiding the UX friction of shipping separate binaries like `WEBBROWSER`/`WEBBROWSER80`, with a clean fallback to split into an overlay only if the 24 KB resident ceiling is ever approached):

- **Vertical Scroll Mode (User-Selectable in `about:config` / Hotkey):**
  - **Standard Mode (Default — 23 Rows, Top Chrome, `8 px` Row Step):** Tab bar + Address bar stay fixed on Rows `0–1`; the 23-row viewport scrolls in crisp 8-px character-row steps (~9–16 ms REU DMA / ~35 ms CPU + ~15 ms new row → **~20–30 rows/sec** REU, **~15 rows/sec** stock/GeoRAM; ~12 ms in 40-col Text/BBS mode). Inline Sprites `2–7` step by `±8 px` on the same VBlank, Koala splits stay row-aligned, `F1`/`F3` / `Page Up`/`Down` jumps 20 rows (2-row overlap), and dragging Sprite 1's scrollbar thumb scrubs smoothly with redraw on release.
  - **Smooth Mode (Opt-In — 20 Rows, Bottom Chrome, 50/60 Hz `1 px` Hardware `YSCROLL`):** Moves Tab bar + Address bar + Status bar to **Rows `22–24`** with **`RSEL=0`** (`$D011` bit 3 = 0) clipping the top border cleanly and **Rows `20–21`** acting as a blank absorber band. `$D011` `YSCROLL` (`0..7` px) is set once during VBlank — **zero fragile mid-screen FLD hacks**, identical on PAL 6569 and NTSC 6567, and 100% REU-DMA-safe! Seven out of 8 vertical pixel steps cost **~30 cycles/frame (`0.15%`)** (zero VRAM copy, only `$D011` + `±1 px` inline Sprite Y + `+yscroll` on Koala `$D012` splits); every 8th pixel triggers the smaller 20-row coarse shift (`6,080 B`: **~6 ms** REU DMA / **~24 ms** GeoRAM or stock 64 KB).
- **Horizontal Scroll Mode (In-Browser `Wrap` vs. `Scroll` Toggle):**
  - **Wrap (Default):** Content word-wraps to viewport width (`40` / `80` / GEOS); zero horizontal scrollbar so maximum vertical height is preserved.
  - **Scroll (Opt-In Toggle):** Reserves **1 row at the bottom of the viewport** for a clickable/draggable horizontal scrollbar (for wide `<pre>`, `<table>`, or 80-col ANSI BBSes on a 40-col screen). Pans via fast column steps in Standard Mode (`<10 ms` Text / ~`15–25 ms` REU Hi-Res), or genuine **50/60 Hz `1 px` hardware horizontal panning** (`$D016` `XSCROLL` `0..7` + `CSEL=0` 38-col side-border clip, zero badline interference, keeping chrome stationary!) when paired with Smooth Mode.

### SID Audio & Safe Sound Architecture (`$D400–$D418`)

Uses the idle MOS 6581/8580 SID natively (100% real-hardware portable across C64, C128, GEOS, VICE, and `c64ermu`; ~400 B resident SFX/sequencer + ~1 KB optional clean-room ambient tune in overlay/REU; ~50 Phi2 cycles/frame = `<0.3%` CPU):

- **Terminal & UI Feedback (Global Mute in Status Bar & `about:config`):**
  - Authentic terminal `BEL` (`0x07`) bell + subtle 2-note background-tab unread ping (**ON by default**).
  - Ascending/descending 3-note SID arpeggios for Download Complete vs. Error/404 (**ON by default**).
  - Tactile ~20 ms SID triangle micro-clicks on link click, tab switch, and right-click context menu (**opt-in**).
  - Pure-SID ~1 s 3-voice DTMF dial-tone + carrier chirp when dialing from the BBS Phonebook (**opt-in**).
- **Safe Music & Web Audio (Zero Untrusted 6502 Code Execution):**
  - **BBS ANSI Music (`ESC\[M ...`, opt-in):** Bounded pure-text note/tempo parser (max 128 notes per sequence) routed to SID Voice 1.
  - **`.sid` & `<audio>` Safety:** Never auto-executes downloaded `.sid` 6502 machine code; clicking `.sid` links routes cleanly to the Download Manager (for `c64ermu`'s SID Player or real C64 players).
  - **Pure-Data Web Note Stream (`audio/x-c64-sidnotes`):** Optional `<bgsound>` / tiny web chimes transcoded by `RetroNetProxy` into bounded `(delay, voice, pitch, waveform)` register-data tuples (`<= 2 KiB`) played safely by our resident VBlank sequencer.
  - **Built-In Clean-Room Ambient Chiptune (`OFF` by default):** Original Apache-2.0 ~1 KB SID background track toggleable in `about:config`.

---

## 6. Protocol Security & Minimal-Implementation Matrix

Every remote server (Web, BBS, Gopher, FTP) is **untrusted attacker-controlled input**. All protocols inherit `umnet::DestinationPolicy` (SSRF blocking loopback, link-local/cloud metadata, RFC 1918 LANs, DNS rebinding) and `--offline` / Competition isolation inside `c64ermu`, **and** enforce strict client-side bounds on the 6510 itself (protecting real-hardware users too!):

| Protocol | Minimal 6510 Implementation Scope | Key Threats | Mandatory Controls & Hard Bounds |
| --- | --- | --- | --- |
| **`http://` & `https://`** | Plain HTTP/1.0 over port 80 (zero 6502 TLS); `https://` sent identically to `RetroNetProxy`, reading `X-C64ermu-Upstream-Scheme: https\|http` purely for visual feedback. Optional Basic Auth (`401`), session/disk-backed cookies (`COOKIES.DAT`) & simple origin storage (`STORAGE.DAT`), `<meta refresh>` (≤3 hops). | CRLF header injection, HTML/CSS parser overflow, redirect loops, executable `.prg` synthesis, cross-origin cookie/storage leakage, disk exhaustion, invisible text. | Reject `\r`/`\n`/control chars in URLs & auth headers; `12 KiB` HTML cap; non-recursive bounded parser (max 32 nesting depth); exact byte-length validation on `image/x-c64-koala` (10,003 B), `hires` (9,000 B), `sprite` (64 B × ≤12); never `JSR`/`JMP` into downloaded bytes; block `javascript:`/`file:`/`data:` schemes; strict origin scoping + `8 KiB` cookie / `16 KiB` storage / `256 KiB` swap disk quotas; session cookies wiped on boot/exit and `Secure` cookies refused on plain `http`; graceful RAM-only fallback on write-protected disks. |
| **`telnet://`** (BBS Tabs) | Minimal RFC 854 IAC state machine (`WILL`/`WONT`/`DO`/`DONT`: accept only `ECHO`, `SGA`, `TTYPE`, `NAWS`; refuse all else), native 40-col PETSCII + minimal 80-col ANSI/VT100 subset (`CSI` cursor/color/clear only), embedded BBS phonebook + `c64ermu.online` refresh. | Hostile ANSI/OSC escape attacks (answerback `ENQ`/`DSR`/`DA` command injection into BBS input!), unbounded `SB..SE` IAC subnegotiations, BBS port SSRF, malicious filenames in Punter/XMODEM/YMODEM. | Drop `SB..SE` payloads > 64 B; **never** auto-reply to `ENQ` (`0x05`), `DSR` (`CSI 6n`), or `DA` (`CSI c`) terminal queries; strip OSC/DCS/APC sequences; sanitize download filenames (strip `:`, `/`, `..`, `@0:` overwrite prefix, control chars; cap 16 chars CBM DOS); classic BBS ports (`6400`, `6502`, `9640`, `64128`, `2323`, `5190`) opt-in via Follow-Up 5 allowlist (SSRF blocks always enforced). |
| **`gopher://`** (Port 70) | RFC 1436 minimal selector send + tab-delimited menu parser (`0` text, `1` menu, `7` search, `9`/`5` binary → Download Manager, `I`/`g` image → Image Tab, `h` URL → Web Tab). | Selector CRLF injection, huge menus exhausting 14 KB heap, binary auto-execution, cross-host SSRF links. | Reject `\r`/`\n`/`\t` in selector before send; cap line length at 256 B and menu at 128 items per page; validate every item's host/port through `DestinationPolicy`; binary items strictly routed to Download Manager (save only). |
| **`ftp://`** (Port 21) | **Strictly Minimal Passive Read-Only Client:** `USER anonymous` / `PASS` (or prompted user), `TYPE I`/`A`, `CWD`, **`PASV` ONLY**, `NLST`/`LIST` directory view, `RETR` single file to Download Manager. **NO `PORT` (Active FTP), NO `STOR`/`DELE`/`MKD`/`SITE`.** | **FTP Bounce SSRF (`PORT` / spoofed `PASV` IP!)**, CRLF command injection in paths, unencrypted credential eavesdropping, directory listing DoS, zip/file bombs filling disk. | **1. Never implement `PORT`.** **2. Ignore the IP inside `227 Entering Passive Mode (h1,h2,h3,h4,p1,p2)` — ALWAYS connect the data socket strictly to the verified control-connection peer IP**, and require `p >= 1024` (refuse privileged ports `< 1024`)! **3. In `c64ermu`'s `SlirpStack`, route FTP data connections through the same `DestinationPolicy` (or optional `RetroNetProxy` FTP-to-HTML bridge so no extra ephemeral ports need opening in `DestinationPolicy`!).** **4. Reject `\r`/`\n` in paths/usernames; warn clearly that FTP is plaintext if non-anonymous login is attempted; cap listing at 128 entries and enforce free-disk / 16 MB transfer cap.** |
| **`about:` & IEC Print** | Local read-only views (`about:config`, `about:cache`, `about:bbs`, `about:c64`, `about:blank`) + `OPEN 4,4` text print. | Infinite print loops / page bombs (TM-026), config corruption. | Print strictly bounded to rendered text lines (no raw untrusted control bytes passed to Device 4; strip PETSCII/ESC printer control sequences outside CR/LF); validate `BROWSER.CFG` fields & checksum on load. |

> [!IMPORTANT]
> **Recommended `ftp://` Security Architecture (Best of Both Worlds):**
> In `c64ermu` builds (where `SlirpStack` intentionally keeps ephemeral TCP ports closed in `DestinationPolicy`), opening arbitrary `PASV` high ports `1024–65535` on the guest would widen `DestinationPolicy`'s port allowlist. Instead, **`RetroNetProxy` can transparently proxy `ftp://` URLs via libcurl over port 80** (rendering clickable HTML directory listings and verified `DestinationPolicy`-gated downloads with zero ephemeral port expansion!), while `GOPHER.OVL`'s minimal native `PASV` FTP client works directly on real hardware or when a user explicitly permits FTP passive ports.

### Apple App Store 4+ & Competition Edition Compliance

- **Certified Competition Edition (`C64ERMU_COMPETITION_BUILD=1`):** Completely excluded (compiled out, not bundled).
- **Apple App Store 4+ (`C64ERMU_APPLE_STORE_RESTRICTED_WEB=1`):** Third-party unmoderated BBSes, arbitrary Gopher/FTP hosts, IRC, and social feeds remain compile-time locked out to preserve the 4+ Age Rating. Users on Apple App Store 4+ still get a rich, full multi-tab experience out of the box via our own curated, read-only, zero-UGC **4+-safe services** on `c64ermu.com` / `c64ermu.online`:
  - `https://c64ermu.com/retro` (Web tab + Koala/Sprite/PETSCII image gallery)
  - `gopher://gopher.c64ermu.online:70` (Curated read-only Gopher showcase)
  - `telnet://bbs.c64ermu.online` (Curated read-only PETSCII Telnet showcase: C64 news, high-score leaderboards, PETSCII art gallery, solo trivia)

---

## 6b. Implemented M1–M3b Baseline & External DHCP / `BREADSURF.CFG` Architecture

### Implemented Baseline (Milestones M1–M3b)

- **Toolchain & Memory Footprint:** Migrated from `cc65` to `llvm-mos` (`mos-c64-clang -Oz -flto`) paired with hand-written 6510 assembly hot routines (`src/asm/c64_hot.S`) for CS8900A `$DE00` packet TX/RX, fast row fills, screen clear, `GETIN`, and VBlank sync. The current monolithic pre-overlay PRG is `36,854 / 36,866 B` with `2,155 B` of stack headroom below `$D000`.
- **Live Networking (Single Active Client IP Interface):** Hardware-agnostic `bs_net_init()` probes in priority order: **RR-Net** (`$DE00` XOR-8 CS8900A, skipped if GeoRAM occupies `$DE00`) → **TFE** (`$DE00` direct CS8900A, skipped if GeoRAM occupies `$DE00`) → **SwiftLink / Turbo232 SLIP** (MOS 6551 ACIA at `$DE00` if no GeoRAM/CS8900A, then `$DF00` if no REU, then `$DF80`; status badge `SLP`) → **Offline** (`OFF`). Includes ARP, IPv4, UDP DNS (compression-pointer loop guard), single-socket TCP (`512 B` window), streaming HTTP/1.0 HTML4/5 parser, hardened RFC 854 Telnet client (`BTM-002` IAC/CSI/ENQ/case-switch filter), and hardened streaming RFC 1055 SLIP encoder/decoder (drops invalid escapes, dangling `ESC` before `END`, oversized frames, and `< 20 B`/non-IPv4 packets, resyncing cleanly on the next `0xC0`).
- **REU / GeoRAM Page Cache & Verified 8 KiB Overlay Swapper:**
  - `page_cache.{h,c}` stores up to `4 × 4 KiB` rendered `bs_page_doc_t` snapshots per tab inside each tab's assigned 32 KiB `extmem_slot`, tagged with a 16-bit case-insensitive URL hash (`bs_url_hash16`) and `scroll_row`. Switching tabs (`1`–`4` or click) and navigating Back/Forward (`<-`/`->`/`[`/`]`/`DEL` or context menu) restore instantaneously via REU DMA / GeoRAM with zero network re-fetch; Reload (`R`) and Close Tab (`X`) explicitly invalidate cached entries, Stock 64 KB falls back cleanly, and `about:cache` displays live `Cache: N pg  Hits: M` metrics.
  - `overlay_mgr.{h,c}` packs `4 × 8 KiB` protocol overlays (`BS_OVL_WEB`, `BS_OVL_TELNET`, `BS_OVL_GOPHER`, `BS_OVL_XFER`) per 32 KiB slot with `BTM-002` `"BSOV"` magic, overlay ID match, payload length cap (`<= 8,180 B`), and 16-bit checksum verification on both registration and readback, with O(1) active-overlay skip.
  - `probe_georam_kb()` in `extmem.c` performs complementary `0x5A`/`0xA5` write/readback plus page-0 vs. page-1 banking checks to eliminate VIC-II open-bus false positives on Stock 64 KB hardware.
- **UI, Mouse, Charset Lock & SID Audio:** Commodore 1351 2-button mouse (`POTX`/`POTY`) + VIC-II Sprite 0 arrow cursor (`$0340`, ptr 13), 9-item right-click / `[F7]` Context Menu (`Back`, `Forward`, `Reload`, `New Web Tab`, `Open BBS Dir`, `about:cache`, `SID Music`, `Mute SID`, `Close Tab`), 32-entry case-insensitive visited-link violet coloring, airtight frame-locked lowercase/uppercase charset (`$0291=$80`, `$D018=$17`), clean-room 2-voice SID background music (`[U]` toggle, `SID:MUS` badge, `[M]` mute), and safe read-only PSID/RSID metadata inspector (zero remote 6502 execution).
- **Automated Verification:** Standalone C99 host suite (`make -C breadsurf/browser test`) and **69/69 TestMate GoogleTests** across all 6 `net/breadsurf/*` binaries (`test_breadsurf_core` 14/14, `test_breadsurf_mouse` 6/6, `test_breadsurf_net` 8/8, `test_breadsurf_html` 28/28, `test_breadsurf_m3b` 6/6, and `test_breadsurf_integration` 7/7 including live hermetic C64 REU cache restore and SwiftLink SLIP HTTP fetch), plus `c64ermu` companion I/O address resolver & concurrent SLIRP+SLIP (`test_io_address_resolver` 8/8, `test_umnet_slip` 11/11).

### Unified `BREADSURF.CFG` & External `DHCP.PRG` Architecture (Milestone M3c — Approved)

Instead of embedding a DHCP client inside resident `BREADSURF.PRG` (where it would consume ~600–1,000 B of precious 6510 code and BOOTP buffer RAM and risk crowding out M2b 80-col Hi-Res and overlays), BreadSurf 64 separates network discovery and configuration into a companion **`DHCP.PRG`** utility coordinated through a single **`BREADSURF.CFG`** file on the active boot device (`*(uint8_t *)0xBA`):

- **Why Separate `DHCP.PRG`:**
  - Keeps `BREADSURF.PRG` small and leaves maximum RAM for rendering, tabs, and overlays.
  - Isolates heavier lease/checksum/state calculations in a dedicated program that only runs when needed.
  - Zero emulator-only assumptions: works identically on real Commodore 64/128 hardware on a home LAN, Ultimate 64, VICE, and `c64ermu`.
- **Unified `BREADSURF.CFG` Contents (Boot Drive `*(uint8_t *)0xBA`):**
  - **Network:** `mode=dhcp|static` (static IP **never** calls `DHCP.PRG`), `dhcp_on_boot=1|0` (defaults to `1` when `mode=dhcp` so cold boots acquire a fresh lease cleanly in ~100 ms on a LAN; user may set `0` to skip boot-time DHCP), `ip`, `netmask`, `gateway`, `dns`, `lease_start`, `lease_t1`, `lease_t2`, `nic_base` (`$DE00`/`$DE10`/`$DF00`/`$DF80`), and optional LAN standalone **`RetroNetProxy` `host:port`**.
  - **Browser Preferences:** `cols=40|80`, `input=mouse1351|neos|joy|keys`, `mouse_port=1|2`, `sid_sfx=0|1`, `sid_music=0|1`, `scroll_mode=jump|smooth`, `horiz_scroll=0|1`.
  - **Full Session & Storage Persistence (mirrored in REU/GeoRAM when present):** open tabs, active tab index, per-tab current URLs, Back/Forward history stacks, scroll positions, in-progress/resumable download state, plus disk-backed session cookies and browser local storage (degrading gracefully to RAM-only on read-only media).
- **Chaining & Lease Renewal Lifecycle:**
  - **Cold Boot:** Read `BREADSURF.CFG` from the boot drive (`$BA`). On read-only media or SLIP, fall back silently to zero-config SLIRP defaults (`10.0.2.15` / `10.0.2.2` / `10.0.2.3`) with zero disk writes. When `mode=dhcp` on writable Ethernet media, launch `DHCP.PRG` if: (1) `BREADSURF.CFG` is missing, (2) `dhcp_on_boot=1`, (3) an RTC detects the lease is past `T1`/`T2`, or (4) no RTC is present and a 1-packet ARP/gateway liveness check fails. `DHCP.PRG` acquires IP/netmask/gateway/DNS + `T1`/`T2`, writes `BREADSURF.CFG`, and chain-loads `BREADSURF.PRG` back.
  - **In-Session `T1`/`T2` Tracking (Works Without an RTC):** While BreadSurf is running, the C64 KERNAL 24-bit jiffy clock (`$A0`–`$A2`, 50 Hz PAL / 60 Hz NTSC, wraps every ~77–93 hours) tracks elapsed lease time with zero extra hardware. When `T1`/`T2` expires — or when DNS/TCP fails and the user accepts **"Renew DHCP"** (also triggerable manually from `about:cache` or the Context Menu) — BreadSurf saves the full session state into `BREADSURF.CFG` (and REU/GeoRAM if attached), chain-loads `DHCP.PRG`, and resumes seamlessly where the user left off.
  - **Cross-Reboot Lease Checks (RTC vs. Stock C64):** When a Real-Time Clock is present (in `c64ermu`, UCI / Clockport / User-Port RTC syncs automatically to host wall-clock time; on real hardware, Ultimate-II+, SmartMOUSE, SD2IEC, or RTC-64), `lease_start` epoch + `T1`/`T2` in `BREADSURF.CFG` allow exact cross-reboot expiration checks. On stock non-RTC C64s, both cold-boot DHCP (`dhcp_on_boot=1`) and optional 1-packet ARP/gateway liveness checks keep the LAN IP valid without requiring an RTC.
  - **`DHCPFORCERENEW` (RFC 3203) Explicitly Omitted:** Consumer and LAN DHCP servers almost never transmit `DHCPFORCERENEW`, and RFC 3203 mandates expensive HMAC-MD5 authentication to prevent trivial LAN DoS spoofing. Omitting it saves resident 6510 code space and avoids an unnecessary attack surface; `T1`/`T2` timers plus manual/error-triggered renewal cover all real-world cases cleanly.

---

## 7. Phased Implementation Roadmap (When Unparked)

| Phase | Deliverables | Est. Footprint & Risk |
| --- | --- | --- |
| **Phase 1 — Core Shell, `extmem` & Web/Image MVP** | Resident Core (`uIP`, `CS8900A`/`SLIP`, `REU` + `GeoRAM` + 64 KB fallback, Hi-Res Bitmap per-cell FG+BG renderer, 1351 2-button mouse + `C=+Click`/`F7` context menus, Tab Bar, Address Bar, `about:`), `WEB.OVL` (`http://`/`https://` visual indicator, CSS colors, `#anchor`, `<blink>`/`<marquee>`, View Source, Full-Screen Image Tab with `Accept:` Koala/Hi-Res/PETSCII/ASCII negotiation, inline multiplexed sprites, raster-split Koala), plus `RetroNetProxy` CIELAB contrast guard + `image/x-c64-koala`/`hires`/`sprite` encoders. | ~24 KB core + ~7.5 KB `WEB.OVL`; highest visual impact first |
| **Phase 2 — Telnet/BBS Tab, Gopher, FTP & Transfers** | `TELNET.OVL` (embedded BBS phonebook + `c64ermu.online` refresh, PETSCII + 80-col ANSI, REU scrollback, `.seq`/`.pet` capture), `GOPHER.OVL` (`gopher://` + `ftp://` PASV/proxy directory browsing), `XFER.OVL` (Download Manager, Punter/XMODEM/YMODEM, IEC Device 4 Print), plus Follow-Up 5 BBS port allowlist & 4+-safe `gopher.c64ermu.online` / `bbs.c64ermu.online` demo servers. | 3 × ~6 KB overlays; leverages Phase 1 tab/REU engine |
| **Phase 3 — Companion GEOS 64/128 App, IRC & Feeds** | `cc65 -t geos-cbm` VLIR port with GEOS proportional fonts + color cells + fixed-width PETSCII BBS canvas, Host-Side Retro IRC Proxy + `IRC.OVL`, and optional `FEED.OVL` (RSS/Bluesky/Mastodon). | Reuses core protocol parsers & proxy contracts |
