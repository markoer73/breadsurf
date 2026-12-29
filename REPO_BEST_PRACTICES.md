# BreadSurf 64 Repository Best Practices & Agent Guide

This document is the canonical specification of repository rules, 6502/C architecture invariants, security discipline, TDD workflow, and commit conventions for all AI assistants (Antigravity, Gemini, Claude, Codex/OpenAI, OpenCode, Cline) and human contributors working on **BreadSurf 64** & **BreadSurf GEOS**.

> [!IMPORTANT]
> All agent entrypoints (`AGENTS.md`, `GEMINI.md`, `CLAUDE.md`, `CODEX.md`, `.clinerules`, `.cursorrules`) are unified symlinks to this file. This directory (`breadsurf/`) is intentionally self-contained so it can be exported directly into its own standalone repository (`github.com/markoer73/breadsurf`) via `git subtree split --prefix=breadsurf`.

---

## 0. Mandatory Pre-Flight Protocol & Iron Laws

1. **Gate 1 — Multi-Agent & Conversation Isolation:** Inspect `git status`, `docs/TASK_QUEUE.md`, and `docs/TASK_LOG.md`. Never modify, stage, or commit files owned by another conversation/agent. Record your active task as `\[<AGENT>-WIP YYYY-MM-DD HH:MM TZ\]` before coding.
2. **Gate 2 — The Iron Law of Architecture (`NO CODE WITHOUT READING ARCHITECTURE FIRST`):** Read [`docs/DESIGN.md`](docs/DESIGN.md) and [`docs/skills/ARCHITECTURE.md`](docs/skills/ARCHITECTURE.md) before modifying code. Enforce:
   - **Zero Emulator Lock-In:** BreadSurf must run on real Commodore 64/128/GEOS hardware (RR-Net/64NIC+/TFE or SwiftLink-SLIP + REU/GeoRAM/stock 64 KB), VICE, Ultimate64, and `c64ermu`. Never rely on emulator-only I/O traps.
   - **Strict Memory & Speed Budgets:** Resident Core `<= 24,576 B` (`$0801–$67FF`), Overlay Window `<= 8,192 B` (`$6800–$87FF`), Working Heap `<= 14,336 B` (`$8800–$BFFF`), and bounded per-frame 1 MHz Phi2 work (`<= 4` packets/frame).
   - **Clean-Room Apache 2.0 / BSD-3 Only:** Zero GPL/copyleft code, zero copyrighted Commodore ROMs, explicitly omitting `WEBSERVER` and `TELNETD`.
3. **Gate 3 — TDD, Blast Radius & Threat Modeling (`NO PRODUCTION CODE WITHOUT A FAILING TEST FIRST`):**
   - Read [`docs/skills/TEST-DRIVEN-DEVELOPMENT.md`](docs/skills/TEST-DRIVEN-DEVELOPMENT.md) and [`docs/skills/NETWORK-SECURITY-PROGRAMMING.md`](docs/skills/NETWORK-SECURITY-PROGRAMMING.md).
   - Every protocol parser, URL parser, terminal escape decoder, file transfer handler, and disk/memory boundary runs the STRIDE Threat-Modeling Step FIRST (`docs/skills/THREAT_SECURITY_MODEL.md`); the abuse case is the **first RED test**.
   - Dual-target testing: host C unit tests (`make test`, milliseconds) + real `cc65` 6502 build (`make c64`, verifying binary size budget) + headless emulator smoke verification (`make smoke`).
   - Concrete security findings become `BSBP-xxx` entries in [`docs/RISK-REGISTER.md`](docs/RISK-REGISTER.md) with fixes filed as tasks in [`docs/TASK_QUEUE.md`](docs/TASK_QUEUE.md).
4. **Gate 4 — The Iron Law of Marcommit (`NEVER AUTO-COMMIT WITHOUT EXPLICIT USER INSTRUCTION`):**
   - Leave working-tree changes uncommitted until explicitly asked (`marcommit` / commit).
   - Follow [`docs/skills/COMMIT_GUIDELINES.md`](docs/skills/COMMIT_GUIDELINES.md): stage explicit file paths only, lint all touched `.md` files with `markdownlint-cli2` (`0` issues), escape square brackets (`\[...\]`) on status tags, complete `TASK_QUEUE.md` / `TASK_LOG.md` / `TASK_LEFT_SUMMARY.md`, and append the mandatory `Co-authored-by:` trailer.

---

## 1. Coding Standards (`docs/skills/CODE_STYLE.md`)

- **Portable C for `cc65` + Host Testing:** Write strict, warning-free C (`-Wall -Wextra`) that compiles cleanly under both `cl65 -t c64` (6502) and host `cc` (`-std=c99`) for hermetic unit tests.
- **No Unbounded Recursion or Dynamic `malloc` in Core Parsers:** The 6510 hardware stack is 256 bytes (`$0100–$01FF`) and heap fragmentation is fatal on 64 KB. Use fixed static/bounded buffers and explicit state machines.
- **License & Include Guards:** Every `.c` and `.h` file starts with the Apache 2.0 header (preserving BSD-3 attribution on any Contiki-derived unit) and uses `#ifndef BREADSURF_<NAME>_H` / `#define BREADSURF_<NAME>_H` (never `#pragma once`).
- **Hardware Separation:** Isolate C64 hardware register pokes (`$D000–$DFFF`) behind clean C headers (`c64_hw.h`, `extmem.h`, `sid_sfx.h`) with host test backends under `#ifdef BREADSURF_HOST_TEST` so every core algorithm is 100% unit-testable on the host.

---

## 2. Deep-Dive Reference Index

- [docs/DESIGN.md](docs/DESIGN.md) — Complete BreadSurf 64 & BreadSurf GEOS architecture, memory map, speed & protocol budgets
- [docs/PLAN.md](docs/PLAN.md) — Phased implementation plan
- [docs/skills/ARCHITECTURE.md](docs/skills/ARCHITECTURE.md) — Subsystem boundaries & open proxy contract
- [docs/skills/TEST-DRIVEN-DEVELOPMENT.md](docs/skills/TEST-DRIVEN-DEVELOPMENT.md) — Red-Green-Refactor & dual-target 6502/host TDD
- [docs/skills/NETWORK-SECURITY-PROGRAMMING.md](docs/skills/NETWORK-SECURITY-PROGRAMMING.md) — Untrusted network input & 6502 parser hardening rules
- [docs/skills/THREAT_SECURITY_MODEL.md](docs/skills/THREAT_SECURITY_MODEL.md) — BreadSurf Threat Register (`BTM-001..BTM-007`)
- [docs/skills/CODE_STYLE.md](docs/skills/CODE_STYLE.md) — `cc65` + portable C style & 6502 performance conventions
- [docs/skills/COMMIT_GUIDELINES.md](docs/skills/COMMIT_GUIDELINES.md) — Marcommit checklist
