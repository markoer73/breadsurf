# BreadSurf 64/128

Free, open-source multi-tab Web, Telnet BBS, Gopher, IRC, RSS/Atom & read-only FTP browser for real Commodore 64, Commodore 128 (2 MHz VDC), GEOS, Ultimate 64, VICE & `c64ermu`.

Clean-room **Apache 2.0** shell + **BSD 3-Clause** (`uIP`/Contiki derivation) network stack — zero GPL and zero copyrighted Commodore ROMs required.

## Downloads & Documentation

- **Direct Downloads (`.d81`, `.d71`, 1541 3-disk `.d64` ZIP, `.prg`, `.cvt`, overlays & `SHA256SUMS.txt`):** [c64ermu.com/breadsurf](https://c64ermu.com/breadsurf)
- **GitHub Releases:** [github.com/markoer73/breadsurf/releases](https://github.com/markoer73/breadsurf/releases)
- **User's Manual & Hardware Setup Guide:** [c64ermu.com/manual/appendix-c-breadsurf-manual](https://c64ermu.com/manual/appendix-c-breadsurf-manual)
- **Feature Memory Breakdown & Platform Limits:** [docs/MEMORY_BREAKDOWN.md](docs/MEMORY_BREAKDOWN.md)
- **Standalone Host Proxy (`retro-net-proxy`):** [github.com/markoer73/retro-net-proxy](https://github.com/markoer73/retro-net-proxy)

## Repository Layout

- [`browser/`](browser/) — 6502 C/asm **BreadSurf 64/128** (`BREADSURF.PRG`, `BREADSURF80.PRG`, `BREADSURF128.PRG`, `DHCP.PRG`, `SETUP.PRG`, `LAUNCHER.PRG`, `PROTOCOLS.PRG`, swappable `"BSOV"` overlays, `BREADSURF.CVT` GEOS package, all-in-one `breadsurf.d81` (1581) & `breadsurf.d71` (1571), and zero-swap 1541 3-disk `breadsurf-d64.zip` with `breadsurf-c64-40.d64`, `breadsurf-c64-80.d64`, and `breadsurf-c128-geos.d64`), built with [`llvm-mos`](https://github.com/llvm-mos/llvm-mos-sdk/releases) (`mos-c64-clang -Oz -flto`) + 6510 assembly hot layers, and host-tested with standard C99.
- [`docs/`](docs/) — Architecture design, milestone plan, memory breakdown, task tracking, and skills.
- [`build.sh`](build.sh) — Standalone build, test, GitHub Release staging (`./dist/`), and **Option B** `c64ermu.com/breadsurf` mirror sync (`--stage-web`).

## Quick Build, Test & Release (Option B Mirror)

Requirements: host C99 compiler (`cc`) for unit tests; [`llvm-mos-sdk`](https://github.com/llvm-mos/llvm-mos-sdk/releases) (`mos-c64-clang`) and `c1541` (VICE) for C64/C128 `.prg`/`.ovl`/`.d81` builds.

```sh
# Fast hermetic host C99 unit & security tests (no llvm-mos required)
./build.sh test

# Build C64/C128 binaries, overlays, GEOS .cvt, and breadsurf.d81 + budget size checks
./build.sh all

# Stage GitHub Release artifacts + SHA256SUMS.txt into ./dist/
./build.sh release

# Option B: stage ./dist/ AND mirror the ~1 MB release bundle to sibling ../c64ermu/web/site/breadsurf/
# (keeps short direct URL http://c64ermu.com/breadsurf/breadsurf.d81 for real C64s & OTA updates)
./build.sh release --stage-web
```

From a sibling `c64ermu` checkout (`../c64ermu`), `./scripts/build.sh breadsurf-browser` and `./scripts/build.sh breadsurf` automatically discover `../breadsurf` (or `$BREADSURF_DIR`).

## Issues, Discussions & Contributing

- **Bug Reports & Website Rendering Issues:** Open one of the structured forms under [Issues](https://github.com/markoer73/breadsurf/issues/new/choose).
- **Feature Requests, Setup Q&A & 20s Real-Hardware Clips:** Post in [Discussions](https://github.com/markoer73/breadsurf/discussions).
- **Pull Requests:** Please read [CONTRIBUTING.md](CONTRIBUTING.md) first (DCO `Signed-off-by:` + clean-room Apache 2.0 origin required; bug and packaging fixes only during Wave 0).

## License

Licensed under the [Apache License 2.0](LICENSE) (with existing `uIP`/Contiki-derived network stack notices preserved under BSD 3-Clause).

---

Built by the creator of c64ermu — free downloads & updates at [c64ermu.com/breadsurf](https://c64ermu.com/breadsurf) | companion proxy at [github.com/markoer73/retro-net-proxy](https://github.com/markoer73/retro-net-proxy).
