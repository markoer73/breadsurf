# Network Security Programming for BreadSurf 64

Every remote Web server, BBS, Gopher hole, FTP server, and proxy response is **attacker-controlled untrusted input** arriving into a 64 KiB 6510 machine with no MMU.

## Core Rules (No Exceptions)

1. **Fixed Bounds & Zero Unchecked Copies:** Never trust a length field, line length, or escape count from the wire. Every buffer has a compile-time cap; every write checks remaining capacity before storing a byte.
2. **Zero Recursion & Zero `malloc` in Parsers:** The 6510 stack is 256 bytes (`$0100–$01FF`). All HTML, CSS, URL, Telnet IAC/ANSI, Gopher, and FTP parsers must be iterative state machines with explicit nesting depth caps (`<= 32`).
3. **Zero Executable Auto-Run:** Never `JSR`/`JMP` into downloaded bytes (`.prg`, `.sid`, `.d64`, image payloads). Images (`image/x-c64-koala`, `hires`, `sprite`) and `audio/x-c64-sidnotes` are pure data validated against exact expected byte lengths; executable files route strictly to the Download Manager (save to disk only).
4. **CRLF & Control-Character Injection Guard:** Reject `\r`, `\n`, `\0`, and control bytes (`< 0x20`, `0x7F`) in URLs, HTTP headers, Basic Auth inputs, Gopher selectors, and FTP paths before transmitting a single byte.
5. **FTP Anti-Bounce Hardening:** Strictly read-only, **`PASV` only** (never implement `PORT`). Ignore the IP in `227 Entering Passive Mode (h1,h2,h3,h4,p1,p2)` and always connect the data socket strictly to the verified control peer IP with `port >= 1024`.
6. **Telnet Anti-Injection Hardening:** Drop `SB..SE` subnegotiations `> 64 B`; never auto-reply to `ENQ` (`0x05`), `DSR` (`CSI 6n`), or `DA` (`CSI c`) terminal queries; strip OSC/DCS/APC sequences; sanitize download filenames (strip `:`, `/`, `..`, `@0:`, control chars, cap 16-char CBM DOS).
7. **Disk Quotas & Origin Scoping:** Enforce strict `host` + `path` scoping on cookies/storage (`<= 8 KiB` cookies, `<= 16 KiB` storage, `<= 256 KiB` swap); wipe session cookies on boot/exit; refuse `Secure` cookies over plain `http`; degrade silently to RAM-only on write-protected disks.
8. **Drop, Don't Crash:** Malformed input increments a diagnostic counter and drops cleanly without hanging or corrupting adjacent memory.
