# BreadSurf — Feature Memory Breakdown & Platform Capacity Guide

This document breaks down BreadSurf's memory usage **by user-facing feature** (tabs, granular web rendering capabilities, SID audio, companion protocols, and boot utilities) across every supported Commodore platform and hardware configuration — from a barebone 64 KiB Commodore 64 to a Commodore 128 VDC Native `BOOT` + REU system and the M7 `1 MiB` Magic Desk (`CRT Type 19`) Cartridge edition.

> [!NOTE]
> All feature costs below are expressed in **user-visible capabilities**, not internal source files. On-hardware configuration and live budget enforcement are handled by the on-demand **`SETUP.PRG`** utility (see [Section 5](#5-zero-resident-cost-boot-utilities-dhcpprg-setupprg-protocolsprg) and [`BREADSURF_CFG.md`](BREADSURF_CFG.md)).

---

## 1. All Platforms & Hardware Configurations — Capacity Matrix

Every architecture below maps 1:1 to a systematic `c64ermu` `-ma` shortcut (`breadsurf-<64|128>[-<40|80>]-<stock|reu|cart>`; optional `c` prefix accepted, e.g. `breadsurf-c64-40-reu` == `breadsurf-64-40-reu`). Standalone **`--breadsurf-cart`** also emulates the physical BreadSurf All-in-One Cartridge on any machine model.

| Platform & Hardware | `c64ermu` `-ma` Shortcut | CPU & Speed | Display Modes | Max Open Tabs | Cookie & Storage Vault | Offload / Swap Tier | Web & Protocol Capacity |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **C64 Stock 64K (40-Col)** | `breadsurf-64-40-stock` | 1 MHz 6510 | `40×25` VIC-II Text | `1` default (`2` w/ trade-offs) | `4` slots (`$D600–$D7FF`) | Optional disk swap | Core Web + Rich Text + user-chosen trade-offs (Audio, Images, Telnet, or 2nd tab) |
| **C64 + REU / GeoRAM (40-Col)** | `breadsurf-64-40-reu` *(or `breadsurf`)* | 1 MHz 6510 + DMA | `40×25` VIC-II Text | `2` (`128 KB`) / `4` (`256 KB+`) | `16` slots (`REU ≥ 256 KB`) | `< 8 ms` REU DMA | Full Web + Rich Text + `CSS.OVL`/`JS.OVL` + SID Audio + Companion Protocols via REU |
| **C64 Stock 64K (80-Col)** | `breadsurf-64-80-stock` | 1 MHz 6510 | `320×200` Hi-Res (`80×25`, `4×8` font) | `1` default (`2` w/ trade-offs) | `4` slots (or History in `$D000`) | Tightest map; disk swap | Core Web + Pixel Rich Text + Inline/Full-Screen Images; Protocols chain-loaded |
| **C64 + REU / GeoRAM (80-Col)** | `breadsurf-64-80-reu` *(or `breadsurf80`)* | 1 MHz 6510 + DMA | `320×200` Smooth & Horizontal Scroll | `2` (`128 KB`) / `4` (`256 KB`) / `6–8` (`512 KB–16 MB`) | `4–16` slots (History in REU) | `< 8 ms` REU DMA | Full 80-col Web + Koala/Hi-Res + Extended CSS + Audio + REU Overlays |
| **C128 VDC Native `BOOT` (No REU)** | `breadsurf-128-stock` | 2 MHz 8502 (VIC-II blanked) | `80×25` / `80×50` Interlaced; `640×200` & `640×400` RGBI\* | `4–6` (Bank 1 L1 cache) | `64` slots (`8 KiB` in Bank 1) | `2 µs` MMU Bank 1 switch | **0 B main RAM used for display** — full Web + Audio + Protocols fit without REU |
| **C128 VDC Native `BOOT` (+ REU)** | `breadsurf-128-reu` *(or `breadsurf128`)* | 2 MHz 8502 + REU DMA | `80×25` / `80×50` Interlaced + `640×400` 16-Color RGBI\* | `8` (Bank 1 L1 + Multi-MB L2) | `64–256` slots (Bank 1 + REU) | Zero disk swap (all preloaded) | **Everything ON simultaneously** + multi-MB Back/Forward & image cache |
| **BreadSurf All-in-One Cartridge (C64 / C128)** | `breadsurf-64-cart` *(or `breadsurf-cart`)* / `breadsurf-128-cart` | 1–2 MHz / 20 MHz SCPU + 4-cycle ROM | `40c` / `80c` / `C128 VDC` (Bank `0` C64 + Bank `1` C128) | `8` (64 MB Extended REU `$DF0B`) | `16–256` slots (32 KB SPI FRAM `$DE01–$DE02` → Drive 8) | `4-cycle` ROM + 64 MB REU | 1 MiB Magic Desk Type 19 + 64 MB REU + `$DE10` RR-Net + `$DE28–$DE2B` HID + live on-CPU `CSS.OVL` / `JS.OVL` |

\* `640×400` 16-color (`8×2`) and `80×50` interlaced VDC modes require a `64 KiB` VDC (C128 DCR or upgraded flat C128); `16 KiB` flat C128 systems use `80×25` text + `640×200` monochrome/text modes automatically.

---

## 2. Browser Tabs — Memory Cost & Hardware Scaling

Each open browser tab needs lightweight state in main RAM (active URL, scroll offset, tab title, and history pointers) plus optional Back/Forward page cache space when expansion memory or C128 Bank 1 is present:

| Hardware Tier | Extra Main RAM per Additional Tab | Expansion / Bank 1 Cache per Tab | Maximum Open Tabs | Notes |
| :--- | :--- | :--- | :--- | :--- |
| **Barebone C64 64K (0 KB expansion)** | `534 B` | `0 KiB` (no snapshot cache) | `1` default (up to `2` with trade-offs) | Enabling a 2nd tab on barebone 64K trades off optional features such as SID audio or images |
| **C64 + 128 KB REU** | `150 B` | `32 KiB` (`4` Back/Forward snapshots) | `2` cached tabs | `64 KiB` for tab cache + `64 KiB` for preloaded overlays |
| **C64 + 256 KB REU** | `150 B` | `32 KiB` (`4` Back/Forward snapshots) | `4` cached tabs | `128 KiB` for 4 tabs + cookie spill slot (`16` cookies) + overlays |
| **C64 + 512 KB–16 MB REU / GeoRAM** | `150 B` | `32 KiB` (`4` Back/Forward snapshots) | `4` (40-col bar) / `6–8` (80-col bar) | 40-col screen width caps visible tabs at 4; 80-col fits up to 8 tabs |
| **C128 VDC `BOOT` (No REU)** | `150 B` | Bank 1 L1 cache (`16 KiB` shared) | `4–6` tabs | Instant `2 µs` MMU Bank 1 tab switching with zero REU required |
| **C128 VDC `BOOT` (+ REU)** | `150 B` | `32 KiB` L2 REU slot per tab | `8` tabs | Bank 1 L1 + multi-MB REU L2 history & image cache |

---

## 3. Feature-by-Feature Memory Cost & Trade-Offs

Users on constrained systems (especially barebone 64K C64) can toggle individual capabilities on or off in **`SETUP.PRG`**. On C128 VDC and Cartridge configurations, cold features offload automatically so everything can remain enabled at once.

### 3.1 Always-On Core Engine

| Feature | Main RAM (40-Col) | Main RAM (80-Col) | Main RAM (C128 VDC) | Main RAM (M7 CRT) | What It Provides |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **TCP/IP Networking & Cooperative Fetch** | `14,800 B` | `14,800 B` | `14,800 B` | `14,800 B` | Non-blocking ARP/IPv4/DNS/TCP/HTTP, RR-Net/TFE & SLIP, cancellable `[STOP]` button |
| **Core HTML4/5 Text, Links & History** | `9,600 B` | `9,600 B` | `9,600 B` | `9,600 B` | Streaming HTML parser, hyperlinks, 32-entry visited links, Back/Forward, URL security guards |
| **Browser Chrome, 1351 Mouse & 3-State Cursor** | `12,550 B` | `13,850 B` | `8,400 B` | `7,800 B` | Tab bar, address bar, context menu, smooth/horiz scroll, 3-state cursor (arrow / arrow + mini hourglass / full hourglass) |
| **Core Subtotal** | **`36,950 B`** | **`38,250 B`** | **`32,800 B`** | **`32,200 B`** | Base resident budget before optional features (`46,079 B` cap on 40c, `45,056 B` on 80c, `48,896 B` on C128) |

### 3.2 Granular Web Rendering Features (Individually Toggleable)

| Feature | Main RAM (Stock 64K) | Main RAM (REU / C128 / CRT) | Offloaded Footprint | Description |
| :--- | :--- | :--- | :--- | :--- |
| **Rich-Text Styling & CIELAB Palette** | `920 B` | `920 B` (`600 B` CRT) | `0 B` (`320 B` CRT ROM) | `<b>`, `<i>`, `<u>`, `<s>`, `<code>`, `<mark>`, `<body bgcolor>` + `320 B` `(bg, fg)` harmony lookup table |
| **HTML Frames (`<frame>` / `<frameset>`)** | `340 B` | `340 B` (`0 B` stub on CRT) | `0 B` (`340 B` CRT ROM) | Classic multi-frame directory and sub-frame navigation |
| **Inline & Full-Screen Image Viewer** | `1,120 B` | `1,120 B` (`270 B` CRT) | `0 B` (`850 B` CRT ROM) | Koala (`160×200`), Hi-Res (`320×200`), and C128 VDC `640×200` / `640×400` 16-color streaming via `Accept:` header |
| **Retro `<blink>` & `<marquee>` Effects** | `220 B` | `220 B` (`40 B` CRT) | `0 B` (`220 B` CRT ROM) | Classic 1990s animated text effects |
| **Extended CSS Engine (`WEB.OVL`)** | `3,224 B` (if forced resident) | `120 B` stub | `3,224 B` (REU / Bank 1 / ROM) | Full CSS color/background/weight/style rules & image payload validators |
| **Cookies & Client Storage (`COOKIES.OVL`)** | `380 B` (40c) / `1,650 B` (80c no-REU) | `380 B` stub | `1,518 B` (Under I/O `$D000` / Bank 1 / ROM) | `4` slots (Stock), `16` slots (`REU ≥ 256 KB`), or `64` slots (C128 Bank 1), persisted in `COOKIES.DAT` |
| **NTP Cookie Expiry (`NTP.OVL`, Opt-In `[T]`)** | `0 B` (off by default) | `0 B` (`.bss` staging under KERNAL) | `5,395 B` (REU Bank 2 `$8000` + `192 B` table `$A000`) | RFC 6265 `Expires=` / `Max-Age=` parser & live cookie expiry filtering; default ON on C64 40c & C128 with `REU ≥ 256 KB`, opt-in elsewhere |

### 3.3 Audio & SID Features (Individually Toggleable)

| Feature | Main RAM (Stock 64K) | Main RAM (M7 CRT) | Description |
| :--- | :--- | :--- | :--- |
| **Startup & UI Sound Effects (SID Voice 1)** | `480 B` | `200 B` | Click, navigation, error, and terminal bell tones — disable on barebone 64K to reclaim RAM |
| **Background 2-Voice SID Music (Voices 2–3)** | `960 B` | `260 B` | Clean-room chiptune synth + safe read-only PSID metadata viewer — disable on 64K to reclaim almost `1 KiB` |

### 3.4 Companion Protocols & I/O Utilities (Individually Toggleable)

| Feature | Main RAM (Stock 64K Resident) | Main RAM (REU / C128 / CRT) | Offloaded / Companion Footprint | Description |
| :--- | :--- | :--- | :--- | :--- |
| **Telnet / BBS Terminal + Phonebook** | `3,980 B` (40-col) | `120–180 B` stub | `3,980 B` (REU / Bank 1 / ROM / companion) | Hardened RFC 854/ANSI/PETSCII client + embedded BBS directory |
| **Gopher Browser (RFC 1436)** | `2,400 B` (if resident) | `90 B` stub | `2,400 B` (`GOPHER.OVL` / `PROTOCOLS.PRG`) | Hardened Gopher menu parser with `hURL:` scheme allowlist |
| **Read-Only FTP & Download Manager** | `3,100 B` (if resident) | `90 B` stub | `3,100 B` (`GOPHER.OVL` / `PROTOCOLS.PRG`) | PASV SSRF-guarded read-only FTP + `512 KiB` pure-data downloads (zero auto-exec) |
| **IEC Device 4 Print & Tier-3 Disk Swap** | `1,200 B` (if resident) | `60 B` stub | `1,200 B` (`GOPHER.OVL` / `PROTOCOLS.PRG`) | Sanitized MPS-801/803 printing + checksummed `"BSSW"` disk swap |

### 3.5 Example Barebone 64K Trade-Offs

On a stock 64K Commodore 64, you cannot fit *every* feature simultaneously — **`SETUP.PRG`** lets you choose what matters most and enforces the exact resident budget before saving:

- **Web-Rich 64K Profile:** Turn off **Background SID Music** (`-960 B`), **UI SFX** (`-480 B`), and **Telnet** (`-3,980 B`) → unlocks **Rich Text + Frames + Inline Images + Cookies + 2nd Tab** cleanly inside 64K.
- **Classic Web + BBS 64K Profile:** Keep **Telnet / BBS** (`3,980 B`), **Rich Text**, and **Cookies**, while turning off **Inline Images** (`-1,120 B`) and **Background SID Music** (`-960 B`) → comfortable single-tab Web + live BBS machine.
- **Expanded C64 (+ REU), C128 VDC, or M7 Cartridge:** Enable **all** web, audio, and protocol features simultaneously with room to spare.

### 3.6 Boot-Time SNTP vs. Opt-In `NTP.OVL` Default Matrix

Every Ethernet-booted machine gets **boot-time RFC 4330 SNTPv4 clock sync** inside `DHCP.PRG` at **`0 B`** resident browser cost (querying DHCP Option 42 or `162.159.200.1` fallback, adjusting `lease_start_epoch`, and programming CIA1/CIA2 Time-of-Day clocks). The runtime **`NTP.OVL`** overlay (`5,395 B`, REU Bank 2 `$8000` + `192 B` 16-entry expiry table at `$A000`) adds RFC 6265 `Expires=` / `Max-Age=` enforcement to the cookie vault and is toggleable via **`[T] NTP:ON/OFF`** in `SETUP.PRG`:

| Hardware Configuration | Boot SNTP (`DHCP.PRG`) | `NTP.OVL` Default (`SETUP.PRG`) | Why |
| :--- | :--- | :--- | :--- |
| **C128 + ≥256 KB REU / Cart** | **ON** (`0 B` resident) | **ON by default** | Zero display RAM + ample REU Bank 2 space; zero resident trade-off |
| **C64 40-Col + ≥256 KB REU / Cart** | **ON** (`0 B` resident) | **ON by default** | REU Bank 2 `$8000` holds `NTP.OVL` cleanly with Tier-1 16-slot cookies |
| **C64 80-Col Hi-Res (+ REU)** | **ON** (`0 B` resident) | **OFF (opt-in)** | Tight `$C500` `.noinit` map keeps `BREADSURF80` lean unless explicitly enabled |
| **C64 + 128 KB REU / GeoRAM** | **ON** (`0 B` resident) | **OFF (opt-in)** | Only 2 REU banks (`128 KB`) or non-DMA GeoRAM — reserved for tab cache |
| **Stock C128 (No REU)** | **ON** (`0 B` resident) | **OFF (opt-in)** | No REU Bank 2; boot SNTP + host/RTC clock still anchor DHCP leases |
| **Stock C64 64 KB (40c / 80c)** | **ON** (`0 B` resident) | **OFF (opt-in)** | No REU; preserves every byte of main RAM for tabs and rich text |

---

## 4. Physical Memory Layouts by Platform

### 4.1 C64 40-Column (`BREADSURF.PRG`, KERNAL Banked Out `$01=$35`)

| Address Range | Size | Purpose |
| :--- | :--- | :--- |
| `$0000–$07FF` | `2,048 B` | Zero Page, 6502 hardware stack, `40×25` Screen RAM, Sprite 0 3-state cursor (`$0340`), boot handoff (`$0390`) |
| `$0801–$BBFF` | `46,079 B` | Resident browser core, CIELAB rich-text palette, and user-enabled resident features |
| `$BC00–$CFFF` | `5,120 B` | `BREADSURF.CFG` / `COOKIES.DAT` disk I/O staging (`$BC00–$C7FF`), C call stack (`$C800–$CDFF`), chain-load trampoline (`$CE00`) |
| `$D000–$DFFF` | `4,096 B` | Hardware I/O; RAM underneath (`$01=$34`) holds `COOKIES.OVL` (`$D000–$D5EF`, `1.5 KiB`) + 4-slot Cookie Vault (`$D600–$D7FF`) |
| `$E000–$FFFF` | `8,192 B` | Live rendered page buffer, TCP/IP packet buffers, tab state, IRQ trampoline (`$FFFA`) |

### 4.2 C64 80-Column VIC-II Bank 3 Hi-Res (`BREADSURF80.PRG`)

| Address Range | Size | Purpose |
| :--- | :--- | :--- |
| `$0000–$07FF` | `2,048 B` | Zero Page, hardware stack, **repurposed idle Bank 0 Screen RAM (`$0400–$07FF`)** used for TCP RX/TX & parser buffers |
| `$0801–$C4FF` | `48,384 B` | Max `45,056 B` PRG + static buffers strictly below `$C500` (80-col UI, `4×8` font, pixel underline/strike/italic engine) |
| `$C500–$CFFF` | `2,816 B` | Soft stack (`$C500–$C7FF`), Bank 3 FG/BG color attributes (`$C800–$CBF7`), Sprites 0–7 (`$CC00–$CDFF`), chain-load (`$CE00`) |
| `$D000–$DFFF` | `4,096 B` | Under-I/O RAM: `COOKIES.OVL` + vault when REU holds tab history; or tab history on barebone 64K |
| `$E000–$FFFF` | `8,192 B` | `320×200` Hi-Res 80-column bitmap RAM (`8,000 B`) & full-screen Koala/Hi-Res image viewer |

### 4.3 C128 VDC Native `BOOT` (128 KiB Dual-Bank @ 2 MHz + 16/64 KiB Dedicated VDC VRAM)

- **Bank 0 (`$0000–$FFFF`, Resident Code @ 2 MHz):** `$0000–$1FFF` Common RAM (`8 KiB`), `$2000–$BFFF` Resident Core + Features (`40 KiB`, ~`16 KiB` free), `$C000–$CFFF` `4 KiB` soft stack, `$D000–$DFFF` Hardware I/O (`$D030` 2 MHz, `$D500` MMU, `$D600` VDC, `$DE00` RR-Net), `$E000–$FFFF` High resident headroom & zero-copy packet buffers (`8 KiB`).
- **Bank 1 (`$0000–$FFFF`, Data, Cookies & Instant Overlays):** `$0000–$1FFF` Common RAM mirror, `$2000–$5FFF` `16 KiB` Active Page DOM (`80×100+` lines), `$6000–$7FFF` **`8 KiB` 64-Slot Cookie & Storage Vault**, `$8000–$BFFF` `16 KiB` preloaded overlays (`2 µs` MMU switch), `$C000–$FFFF` `16 KiB` L1 Multi-Tab Cache (`$D000–$DFFF` is pure RAM in Bank 1).
- **Dedicated 8563/8568 VDC VRAM (`0 B` main RAM cost):**
  - `16 KiB` Flat C128: `80×25` RGBI 16-color text + hardware underline/blink/reverse/alt-charset bold-italic + `640×200` graphics.
  - `64 KiB` C128 DCR / Upgraded VDC: simultaneous `80×25` or **`80×50` interlaced text** + dual 256-glyph fonts + **`640×400` interlaced 16-color (`8×2`) bitmap** (`48,000 B` = `32,000 B` bitmap + `16,000 B` attributes, leaving `17.5 KiB` for text and fonts).

### 4.4 M7 1 MiB Magic Desk Cartridge (`CRT Type 19`, `128 × 8 KiB` Banks)

| Cartridge Banks | Size | Purpose |
| :--- | :--- | :--- |
| Bank `0` | `8 KiB` | C64 cold-boot stub (`CBM80`, `/EXROM=0`), hardware auto-probe (`REU`, `SCPU`, `FRAM`, `$DE10`/`$DE00`/`$DF80`/WiC64), `$CE00` copy trampoline (`$DE00 = $80` ROM unmap) |
| Bank `1` | `8 KiB` | Native C128 cold-boot stub (External Function ROM `"CBM"` at `$8007`, `/EXROM=1, /GAME=1`), launches `BREADSURF128` directly in native C128 2 MHz VDC mode |
| Banks `2–23` | `176 KiB` | `BREADSURF` 40c (`2–7`), `BREADSURF80` 80c (`8–13`), `BREADSURF128` C128 (`14–21`), and `DHCP`/`SETUP`/OTA UI (`22–23`) |
| Banks `24–39` | `128 KiB` | Instant ROM-banked `"BSOV"` overlays & companion protocols (`WEB`, `COOKIES`, `TELNET`, `GOPHER`, `FTP`, `XFER`, `IRC`, `FEED`) |
| Banks `40–47` | `64 KiB` | Static assets (bold/italic `4×8` fonts, CIELAB palettes, BBS phonebook, offline help) — frees kilobytes of low C64 RAM |
| Banks `48–127` | `640 KiB` | Free cartridge expansion headroom (TLS tables, GEOS VLIR, localization, clean-room 65816 utilities) |
| Optional `$DE01–$DE02` | `32 KiB` NVRAM | External **SPI FRAM (`FM25W256`)** for instant atomic A/B `BREADSURF.CFG` (`4 KiB`) + `COOKIES.DAT` (`28 KiB`) — zero `/IO2` conflict with physical 16 MB REUs & Ultimate 64 (falls back to Drive 8 / RAM-only on plain Type 19 carts) |

---

## 5. Zero-Resident-Cost Boot Utilities (`DHCP.PRG`, `SETUP.PRG`, `PROTOCOLS.PRG`)

Because BreadSurf chain-loads binaries cleanly via the `$CE00` trampoline, utilities are **100% unloaded** before the browser starts — costing **`0 B`** of resident browser RAM:

1. **Lean `DHCP.PRG` (`16,132 / 16,384 B`, cap `≤ 16 KiB`):** Runs on boot in DHCP mode, acquires/renews IPv4 + DNS + Option 42 NTP server, performs a clean-room RFC 4330 SNTPv4 wall-clock sync (anchoring `lease_start_epoch` and programming CIA1/CIA2 TOD in BCD, with UCI RTC fallback when offline), displays a 5-second feature summary banner, and chains directly into the browser. Kept under `16 KiB` for fast stock-1541 cold boots (`~400 B/s`) and compact 2-bank (`16 KiB`) Magic Desk CRT fit.
2. **On-Demand `SETUP.PRG` (`12,111 / 16,384 B`, cap `≤ 16 KiB`):** Loaded **only on first boot** (when `BREADSURF.CFG` does not exist yet) or when explicitly requested via **`F1`** / **`S`** during the 5-second banner or from the in-browser menu. Auto-detects the machine (`C64` vs. `C128`, `16K/64K VDC`, `REU`/`GeoRAM` size, `Cartridge`), suggests the optimal hardware-tailored preset (including hardware-aware `[T] NTP` defaults), lets the user toggle every granular feature and tab limit, and **blocks saving any over-budget configuration**.
3. **Companion Suite `PROTOCOLS.PRG` (`3.9 / 16 KiB`) + `GOPHER.OVL` (`7.9 / 8 KiB`):** Houses Gopher, Read-Only FTP, Download Manager, IEC Device 4 Printer, and Tier-3 Disk Swap outside resident browser RAM so rich web browsing always has top priority.

---

## See Also

- [BREADSURF_CFG.md](BREADSURF_CFG.md) — `BREADSURF.CFG` (`"BSCF"`) & `COOKIES.DAT` (`"BSCK"`) format specification
- [PLAN.md](PLAN.md) — Milestone roadmap (M1–M7) & live multi-hardware TDD boot matrix
- [OPTIMIZATION_POLICY.md](OPTIMIZATION_POLICY.md) — Web-First multi-binary & measured 6510 optimization policy
