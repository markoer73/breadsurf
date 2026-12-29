# BreadSurf 64 Threat & Security Model

This document maintains the threat register for **BreadSurf 64** & **BreadSurf GEOS**. Concrete audit findings and remediation tracking live in [`../RISK-REGISTER.md`](../RISK-REGISTER.md) (`BSBP-xxx`) and [`../TASK_QUEUE.md`](../TASK_QUEUE.md).

## Trust Boundaries

| Boundary | Untrusted Input | Protected Asset |
| --- | --- | --- |
| `Remote Server / Proxy -> 6510 Parsers` | HTTP/HTML/CSS, Koala/Sprite/SID-notes, Telnet/ANSI, Gopher, FTP | 64 KiB C64 RAM, 256 B stack, VIC-II/SID state |
| `User Input / Remote Link -> Outbound Wire` | Untrusted URLs, selectors, FTP paths, auth prompts | Outbound protocol integrity, host network (no CRLF/FTP bounce/SSRF) |
| `Remote Downloads / Cookies -> Drive 8/9` | Punter/XMODEM/YMODEM filenames, cookies, client storage, swap | User floppy/SD2IEC data integrity & capacity |
| `Store / Competition Distribution` | Apple App Store 4+ UGC rules & Competition Mode isolation | App Store 4+ rating & certified replay integrity |

## Consolidated Threat Register (`BTM-001..BTM-007`)

| Threat ID | Summary | Scope | Priority | Primary Controls & Evidence |
| --- | --- | --- | --- | --- |
| `BTM-001` | URL / Gopher selector / FTP path CRLF injection & dangerous scheme (`javascript:`, `file:`, `data:`) execution | `src/core/url.c` | high | Strict scheme allowlist (`http`, `https`, `telnet`, `gopher`, `ftp`, `about`), control-char/CRLF rejection, fixed buffer caps, port `1..65535` validation (`tests/test_url.c`) |
| `BTM-002` | 6510 RAM / 256 B stack exhaustion via oversized HTML, deep nesting, huge Gopher/FTP menus, or tab/extmem overflow | `src/core/tabs.c`, `src/core/extmem.c`, overlays | high | Iterative bounded parsers, 12 KiB HTML cap, 128-entry menu cap, RAM+width-capped tab slots (`tests/test_tabs.c`, `tests/test_extmem.c`) |
| `BTM-003` | Remote binary / `.sid` / `.prg` auto-execution via Web, Gopher, FTP, or BBS transfers | Download Manager & `WEB.OVL` | critical | Pure-data-only validation on Koala/HiRes/Sprite/`sidnotes`; zero `JSR`/`JMP` to downloaded payloads; CBM filename sanitization (no `@0:` overwrite or traversal) |
| `BTM-004` | Telnet ANSI/OSC answerback injection (`ENQ`, `DSR`, `DA`) & unbounded `SB..SE` IAC floods | `TELNET.OVL` | high | Zero auto-reply to terminal queries, strip OSC/DCS/APC, drop `SB..SE > 64 B` |
| `BTM-005` | FTP Bounce SSRF (`PORT` command or spoofed `PASV` IP) & plaintext credential leakage | `GOPHER.OVL` / Proxy | high | Strictly read-only `PASV`-only, ignore `PASV` IP (pin to control peer IP, `port >= 1024`), prefer `RetroNetProxy` FTP bridge in `c64ermu`, plaintext login warning |
| `BTM-006` | Cross-origin cookie/storage leakage, `Secure` cookie downgrade over HTTP, or floppy/SD2IEC disk exhaustion | Tier-3 Disk Swap & Storage | medium | Origin (`host`+`path`) scoping, hard quotas (`8 KiB` cookies / `16 KiB` storage / `256 KiB` swap), `Secure` refused on `http`, write-protect RAM fallback |
| `BTM-007` | Apple App Store 4+ UGC violation or Competition Mode inclusion | `c64ermu` integration | high | Excluded from `C64ERMU_COMPETITION_BUILD=1`; Apple 4+ locked to `c64ermu.com`/`c64ermu.online` + 4+-safe read-only demo Gopher/Telnet showcase |
