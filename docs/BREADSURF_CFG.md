# `BREADSURF.CFG` Format & Manual Editing Guide

`BREADSURF.CFG` is the unified persistent configuration file stored on the BreadSurf boot drive (Device 8–11, inside `breadsurf.d81` or on SD2IEC/real floppy).

You can edit it interactively **on the Commodore 64/128** via **`DHCP.PRG` / on-demand `SETUP.PRG` Setup Mode** (press **`F1`** or **`S`** during the 5-second boot countdown, or press **`D`** inside BreadSurf), or inspect and patch the binary offline using the specification below. For the full per-feature memory cost table and hardware limits across all C64, C128 VDC, and Cartridge platforms, see [`MEMORY_BREAKDOWN.md`](MEMORY_BREAKDOWN.md).

---

## 1. Interactive Setup (`DHCP.PRG`)

When `DHCP.PRG` runs (automatically on cold boot in DHCP mode, or directly via `LOAD"DHCP",8,1`):

| Key | Action |
| :--- | :--- |
| **`F1` or `S`** | Open interactive **BreadSurf Setup** menu |
| **`SPACE` or `RETURN`** | Skip remaining boot countdown and launch immediately |
| **`RUN/STOP`** | Abort DHCP wait and boot offline |

Setup options (`1`–`9`):

1. **Display:** `40-col` (`BREADSURF`) or `80-col` (`BREADSURF80`)
2. **Network:** `DHCP` or `Static` (static never triggers DHCP on boot)
3. **DHCP on boot:** `ON` (default) or `OFF` (reuse valid lease / ARP check)
4. **Memory Plan:** `AUTO` / `RICH` (Web CSS + Hi-Res fonts + max cache) / `SESS` (Cookies + CSS + max overlays) / `CUST`
5. **Cookies (`COOKIES.OVL`):** `ON` / `OFF` (toggles `BS_MOD_COOKIES`, clears `AUTO`)
6. **Rich CSS (`WEB.OVL`):** `ON` / `OFF` (toggles `BS_MOD_WEB_CSS`, clears `AUTO`)
7. **Cache/Overlay Split:** `Balanced` / `MaxCache` / `MaxOVL`
8. **SID Audio:** `SFX+Music` / `SFX` / `Muted`
9. **Boot Delay:** `0`–`9` seconds (default `5`)

Press **`B`** or **`RETURN`** to save `BREADSURF.CFG` and launch BreadSurf, or **`Q`** to discard and boot.

---

## 2. Binary Container Format (`"BSCF"` v1)

When stored on Commodore DOS disk via `SAVE`/`LOAD` (`SA=0`), the file starts with a **2-byte PRG load address** followed by the **10-byte `"BSCF"` header** and the **`bs_cfg_t` payload** (all multi-byte integers are little-endian):

| Offset (after 2 B PRG hdr) | Size | Field | Value / Notes |
| :--- | :--- | :--- | :--- |
| `0x00` | `4 B` | `magic` | ASCII `'B' 'S' 'C' 'F'` |
| `0x04` | `1 B` | `version` | `1` |
| `0x05` | `1 B` | `flags` | Reserved (`0`) |
| `0x06` | `2 B` | `payload_len` | `sizeof(bs_cfg_t)` (little-endian) |
| `0x08` | `2 B` | `checksum16` | `bs_cfg_checksum16(payload)` (little-endian) |
| `0x0A` | `payload_len` | `payload` | Packed `bs_cfg_t` struct below |

---

## 3. `bs_cfg_t` Field Reference (in Exact Struct Order)

| Field | C Type | Default | Valid Range / Values |
| :--- | :--- | :--- | :--- |
| `lease_start_epoch` | `uint32_t` | `0` | Unix epoch seconds from UCI RTC (`0` if non-RTC) |
| `lease_t1_sec` | `uint32_t` | `0` | DHCP T1 renewal interval (seconds) |
| `lease_t2_sec` | `uint32_t` | `0` | DHCP T2 rebind interval (seconds) |
| `dl_offset` | `uint32_t` | `0` | Resumable download byte offset |
| `proxy_port` | `uint16_t` | `0` | Standalone `Retro Net Proxy` port (`0` = default/SLIRP) |
| `nic_base` | `uint16_t` | `0x0000` | `0x0000` (Auto), `0xDE00`, `0xDE10`, `0xDF00`, `0xDF80` |
| `net_mode` | `uint8_t` | `0` | `0` = DHCP, `1` = Static |
| `dhcp_on_boot` | `uint8_t` | `1` | `0` = skip when lease valid, `1` = run DHCP on boot |
| `ip[4]` | `uint8_t\[4\]` | `10.0.2.15` | Must not be `0.0.0.0` or `255.255.255.255` |
| `netmask[4]` | `uint8_t\[4\]` | `255.255.255.0` | IPv4 subnet mask |
| `gateway[4]` | `uint8_t\[4\]` | `10.0.2.2` | IPv4 default gateway |
| `dns[4]` | `uint8_t\[4\]` | `10.0.2.3` | IPv4 DNS server |
| `proxy_ip[4]` | `uint8_t\[4\]` | `0.0.0.0` | Optional LAN `RetroNetProxy` IPv4 |
| `ntp_ip[4]` | `uint8_t\[4\]` | `0.0.0.0` | RFC 2132 Option 42 or user NTP server IPv4 (`0.0.0.0` = public anycast fallback `162.159.200.1`) |
| `cols` | `uint8_t` | `40` | `40` (`BREADSURF`), `80` (`BREADSURF80`), or `128` (`BREADSURF128` C128 VDC) |
| `input_mode` | `uint8_t` | `0` | `0..3` |
| `mouse_port` | `uint8_t` | `1` | `1` or `2` (Control Port) |
| `sid_sfx` | `uint8_t` | `1` | `0` = muted, `1` = enabled |
| `sid_music` | `uint8_t` | `0` | `0` = off, `1` = enabled |
| `scroll_mode` | `uint8_t` | `0` | `0` = Standard (23r), `1` = Smooth (20r) |
| `horiz_scroll` | `uint8_t` | `0` | `0` = Wrap, `1` = Horizontal Scroll |
| `module_flags` | `uint8_t` | `0x8F` | Bitmask (see Section 4) |
| `web_flags` | `uint8_t` | `0x1F` | Granular Web toggles (`0x01` RichText, `0x02` Frames, `0x04` Images, `0x08` Blink/Marquee, `0x10` Print/Swap) |
| `tab_limit` | `uint8_t` | `0` | `0` = Auto by hardware, `1..8` = explicit open-tab cap (validated against hardware RAM) |
| `cache_overlay_split` | `uint8_t` | `0` | `0` = Balanced, `1` = MaxCache, `2` = MaxOVL |
| `boot_delay_sec` | `uint8_t` | `5` | `0..9` seconds |
| `vdc_mode` | `uint8_t` | `0` | `0` = Auto (`640x400i` on 64K VDC, `640x200` on 16K), `1` = `640x200`, `2` = `640x400i` |
| `ntp_enabled` | `uint8_t` | `0` | `0` = boot-time SNTP only, `1` = load opt-in `NTP.OVL` (`[T]` in Setup) for cookie `Expires=` / `Max-Age=` enforcement (recommended `1` on C64 40c & C128 with `REU ≥ 256 KB`) |
| `active_index` | `uint8_t` | `0` | Active tab index (`< tab_count` when `tab_count > 0`) |
| `tab_count` | `uint8_t` | `0` | `0..4` |
| `dl_active` | `uint8_t` | `0` | `0` or `1` |
| `dl_filename` | `char\[17\]` | `""` | NUL-terminated DOS filename |
| `dl_url` | `char\[96\]` | `""` | NUL-terminated download URL |
| `tabs\[4\]` | `bs_cfg_tab_t\[4\]` | zeroed | Open tabs, scroll row & up to 4 history URLs each |

> Cookie and client-storage state is **no longer part of `BREADSURF.CFG`**; it lives in the dedicated `COOKIES.DAT` file (Section 5), so configs can be copied, backed up, or hand-edited without touching logins.
>
> **Fail-closed validation:** Any invalid magic, version, length, checksum, `nic_base`, `ip`, `cols`, `mouse_port`, `cache_overlay_split > 2`, or `boot_delay_sec > 9` automatically resets `BREADSURF.CFG` to safe defaults in memory.

---

## 4. `module_flags` Bitmask

| Bit | Mask | Constant | Purpose |
| :--- | :--- | :--- | :--- |
| `0` | `0x01` | `BS_MOD_COOKIES` | Enable `COOKIES.OVL` (`$D000–$D5EF` code + `$D600–$D7FF` vault) and `COOKIES.DAT` persistence |
| `1` | `0x02` | `BS_MOD_WEB_CSS` | Enable `WEB.OVL` extended CSS engine |
| `2` | `0x04` | `BS_MOD_SID_MUSIC` | Enable background SID music module |
| `3` | `0x08` | `BS_MOD_TELNET` | Enable Telnet / BBS module |
| `4` | `0x10` | `BS_MOD_GOPHER` | Enable Gopher module |
| `5` | `0x20` | `BS_MOD_FTP` | Enable FTP / download module |
| `6` | `0x40` | `BS_MOD_HIRES_FONTS` | Enable custom 80-col bold/italic `4×8` font tables |
| `7` | `0x80` | `BS_MOD_AUTO_PRESET` | Auto-select optimal layout for detected hardware |

---

## 5. Cookie Persistence: `COOKIES.DAT` (`"BSCK"` v1)

Cookies and client-storage entries live in a dedicated `COOKIES.DAT` file on the boot disk, separate from `BREADSURF.CFG`. Resetting, copying, or hand-editing the config never touches logins, and wiping cookies never touches network/module setup.

| Property | Value |
| :--- | :--- |
| Filename | `COOKIES.DAT` (11 chars) |
| On-disk size (Tier 0) | `524 B` (`2 B` PRG load address + `522 B` container) |
| On-disk size (Tier 1) | `2,060 B` (`2 B` PRG load address + `2,058 B` container) |
| Container | `10 B` `"BSCK"` header + `4 × 128 B` (Tier 0) or `16 × 128 B` (Tier 1) raw vault slots |
| Header | magic `BSCK`, version `1`, reserved `0`, payload length LE16 = `512` or `2,048` (whitelisted), checksum16 over the payload |
| Vault slots | `flags` (`0x01` used, `0x02` storage, `0x04` secure), `host[39]`, `key[24]`, `val[64]` (NUL-terminated, validated) |
| Runtime vault | `4 × 128 B` at `$D600–$D7FF` — genuine RAM underneath the SID window, reached with `$01=$34` (CHAREN=0). `$D800–$DBFF` is VIC color RAM, `$DC00/$DD00` pages are CIA registers, and `$D600–$D6FF` is the C128 VDC window, so the vault never extends past `$D7FF`. |
| Tier 1 (REU ≥ 256 KB) | The last extmem slot is reserved (`bs_tabs_init` never allocates it); the 12 overflow slots live there. RAM evictions are captured by `COOKIES.OVL` (staged at `$D580`, flushed by the resident stub via one REU DMA) and restored/repersisted at boot/save. 80-col and stock machines stay at Tier 0 (the 80-col memory map is saturated; revisit with the M6 C128/REU memory work). A Tier-1 disk moved to a stock machine degrades gracefully: slots 0–3 import, overflow is dropped on the next save. |

**Lifecycle:**

- **Saved** whenever the session is chained (`[D]` Renew DHCP, display switch, lease `T1` renewal): `save_and_chain` writes `BREADSURF.CFG` first, then `COOKIES.DAT` from the live vault. Saving is skipped when the cookies module is off or `COOKIES.OVL` is not loaded, preserving any existing file.
- **Loaded** at boot after `BREADSURF.CFG` and only when the cookies module is enabled and `COOKIES.OVL` is resident.
- **Fail-closed:** the KERNAL loader is bounded (`max_len = 522`); any magic/version/length/checksum/flag/field violation, truncated or oversized file, or missing file empties the vault (`bs_cookie_init`) and continues with zero cookies.
- **Privacy reset:** scratching `S0:COOKIES.DAT` (or deleting the file) is a complete cookie wipe; the next save recreates it only when a new cookie is set.

> Capacity note: the container is self-describing (header payload length whitelisted to `512`/`2,048`), so Tier-1 disks round-trip across machines; a future C128 edition (M6) can raise the tier further without changing the format rules.

---

## 6. Offline Checksum Helper (Python 3)

If you modify `BREADSURF.CFG` manually on a PC, recompute the 16-bit header checksum so BreadSurf accepts the file:

```python
import struct

def bs_cfg_checksum16(data: bytes) -> int:
    h = 0x9E37
    for b in data:
        h ^= b
        h = ((h << 5) | (h >> 11)) & 0xFFFF
        h = (h + 0x1B87) & 0xFFFF
    return h

def update_cfg_checksum(path: str) -> None:
    raw = bytearray(open(path, "rb").read())
    # Skip 2-byte PRG load header if present.
    off = 2 if raw[2:6] == b"BSCF" else 0
    assert raw[off:off + 4] == b"BSCF", "Not a BSCF config file"
    plen = struct.unpack_from("<H", raw, off + 6)[0]
    payload = bytes(raw[off + 10:off + 10 + plen])
    struct.pack_into("<H", raw, off + 8, bs_cfg_checksum16(payload))
    open(path, "wb").write(raw)
```
