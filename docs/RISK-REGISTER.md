# BreadSurf 64 Risk Register (`BSBP-xxx`)

Tracks concrete security findings discovered during BreadSurf development and audits against [`docs/skills/THREAT_SECURITY_MODEL.md`](skills/THREAT_SECURITY_MODEL.md).

| ID | Status | Summary |
| :--- | :--- | :--- |
| `BSBP-001` | \[OPENCODE-COMPLETED 2026-12-25\] | Cookie vault `$D600–$DDFF` collided with real-hardware decode windows (`$D800–$DBFF` VIC color RAM, `$DC00/$DD00` CIA pages, `$D600–$D6FF` C128 VDC); the emulator correctly modeled this, so persisted vault bytes landed in color RAM/CIAs and were silently lost or corrupted. Fix: vault shrunk to the genuine RAM-under-I/O window `$D600–$D7FF` (4 × 128 B) accessed with `$01=$34`; surfaced by the `COOKIES.DAT` round-trip integration tests (`tests/src/net/test_breadsurf_integration.cpp`). |
| `BSBP-002` | \[OPENCODE-COMPLETED 2026-12-25\] | `bs_cookie_init_impl` in `COOKIES.OVL` executed `tay` while `A=$D6`, so the zeroing loop started at offset `$D6` and filled the vault with `$D6` instead of zeroes — the vault was never actually initialized on real 6510 (host `memset` path was correct). Found via write-trace (`pc=$D022` storing `$D6` to `$D6D6+`); fix: `lda #0` / `tay` / `ldx #4` before the store loop. |
