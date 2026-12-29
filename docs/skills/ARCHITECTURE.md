# BreadSurf 64 Architecture Guide

Authoritative architectural specification: [`../DESIGN.md`](../DESIGN.md).

## Core Invariants

1. **Zero Emulator Lock-In:** Every feature runs on real Commodore 64/128/GEOS hardware (RR-Net/64NIC+/TFE Ethernet or SwiftLink/Turbo232 SLIP + REU, GeoRAM/NeoRAM, or stock 64 KB RAM), VICE, Ultimate64, and `c64ermu`. Optional host proxy enhancements communicate strictly through standard HTTP headers (`X-C64ermu-Upstream-Scheme`) and open pure-data MIME types (`image/x-c64-koala`, `image/x-c64-hires`, `image/x-c64-sprite`, `text/x-c64-petscii`, `audio/x-c64-sidnotes`).
2. **Hard 64 KiB Memory Map:**
   - `$0801–$67FF` (**24.0 KB cap**): Resident Core (`BREADSURF.PRG` — `uIP`, NIC/SLIP driver, `extmem`, VIC-II/IRQ/Sprite engine, Tab/UI/Mouse/Context Menu, SID SFX).
   - `$6800–$87FF` (**8.0 KB cap**): Swappable Protocol Overlay Window (`WEB.OVL`, `TELNET.OVL`, `GOPHER.OVL`, `XFER.OVL`, future `IRC.OVL`/`FEED.OVL`).
   - `$8800–$BFFF` (**14.0 KB cap**): Active Tab Working Heap (parsed display list, `uIP` buffer, fonts, visited-link hash ring, active-origin cookie/storage slice, clipboard).
   - `$C000–$FFFF`: VIC-II Bank 3 (`$C000` Screen RAM, `$C400` Sprites, `$C800` Custom 2 KB Charset, `$D000` Hardware I/O, `$E000–$FF3F` 8 KB Hi-Res/Koala Bitmap directly underneath KERNAL ROM).
3. **3-Tier Extended Storage (`extmem`):** Main RAM → REU (`$DF00` DMA) / GeoRAM (`$DE00`/`$DFFE`/`$DFFF`) → optional Tier-3 Disk Swap (`SWP00.DAT..`, `COOKIES.DAT`, `STORAGE.DAT` on writable Drive 8/9, silent RAM-only fallback on write-protected disks).
4. **Dynamic Tab Budget:** `max_tabs = min(display_width_cap, ram_tab_cap)` (`<= 4` tabs in 40-col; `<= 8` in 80-col/GEOS).
5. **Hardware Abstraction & Two-Component Layout:**
   - `browser/` holds the 6502 C/asm **BreadSurf 64** & **BreadSurf GEOS** client. All pure protocol/budget/state modules live in `browser/src/core/` with zero direct hardware pokes; C64 hardware register access (`VIC-II`, `SID`, `CIA1`, `REU`, `GeoRAM`, `CS8900A`) is isolated behind thin headers so `make test` runs full unit + abuse-case tests natively on the host in milliseconds.
   - Standalone [`retro-net-proxy`](https://github.com/markoer73/retro-net-proxy) (checked out as a sibling `../retro-net-proxy` repo or via `$RETRO_NET_PROXY_DIR`) holds the standalone C++20 `retro-net-proxy` daemon for real-hardware C64 users, sharing the 13 canonical `umnet::RetroNetProxy` / `RetroJsEngine` / `CnpServer` / `ProxyDiscovery` / `DestinationPolicy` / `png_loader` files byte-for-byte with `c64ermu` (verified via `scripts/sync_retro_proxy.sh --check`).
