# BreadSurf 64 C & 6502 Code Style

- **Dual-Compile Portable C:** Target `cc65` (`cl65 -t c64 -O`) and host `cc -std=c99 -Wall -Wextra -Werror`. Avoid GCC/Clang-only extensions, C99 VLAs, and `//` assumptions in headers that break strict ANSI/C89 `cc65` builds (declare local variables at the top of blocks in `.c` files!).
- **Explicit Integer Widths:** Always use `<stdint.h>` (`uint8_t`, `uint16_t`, `uint32_t`, `int8_t`) — never rely on `int` being 32-bit (`int` is 16-bit on `cc65`!).
- **6502-Friendly Idioms:**
  - Prefer `uint8_t` loop counters and unsigned comparisons (`< 256`).
  - Prefer `static` / fixed arrays over stack-allocated large structs (6502 software stack in `cc65` is slow and small).
  - Avoid `cc65 2.18 -O` ternary expressions selecting between two stack-local `uint8_t` variables (`(a < b) ? a : b` can miscompute stack offsets under `-O`); use an explicit `if / else` instead.
  - Never use recursion or `malloc`/`free` in parsers.
- **Formatting & Headers:**
  - 2-space indentation, K&R braces, `lower_snake_case` filenames.
  - Apache 2.0 license header on every `.c` and `.h` file (preserving BSD-3 headers on Contiki-derived files).
  - Include guards: `#ifndef BREADSURF_<NAME>_H` / `#define BREADSURF_<NAME>_H` (never `#pragma once`).
  - Doxygen `/** ... */` comments on every public function and struct in `include/breadsurf/*.h`.
