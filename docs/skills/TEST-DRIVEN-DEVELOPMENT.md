# Test-Driven Development (TDD) for BreadSurf 64

## The Iron Law

```text
NO PRODUCTION CODE WITHOUT A FAILING TEST FIRST
```

## Dual-Target Verification Stack

1. **Fast Hermetic Host C Unit & Security Abuse-Case Tests (`make test`):**
   - Compiles portable C core modules (`src/core/*.c`) with the host C compiler (`cc -std=c99 -Wall -Wextra -Werror -DBREADSURF_HOST_TEST`) against minimal C test executables in `tests/test_*.c`.
   - Runs in milliseconds; covers every parser, state machine, memory budget, and STRIDE abuse case.
2. **Real 6502 Cross-Compile & Size Budget Gate (`make c64`):**
   - Compiles the real Commodore 64 binary (`build/breadsurf.prg`) via `cl65 -t c64 -O` and packages `build/breadsurf.d81` via `c1541`.
   - Enforces the **24,576-byte** Resident Core size ceiling automatically in `Makefile`.
3. **Live Headless Emulator Smoke Verification (`make smoke`):**
   - Boots `build/breadsurf.d81` headless in `c64ermu` (or VICE `x64sc`) and verifies clean boot, REU detection, screen banner rendering, and zero CPU JAM.

## Mandatory Cycle

1. **Threat-Modeling Step (Security-Relevant Surfaces):** Name touched trust boundaries, run STRIDE, write the abuse case as the **first RED test**.
2. **RED:** Write the minimal failing test in `tests/test_<module>.c` and run `make test` to observe the expected failure.
3. **GREEN:** Implement minimal portable C code to make all tests pass under both `make test` and `make c64`.
4. **REFACTOR:** Keep functions small, zero recursion, zero dynamic `malloc`, and verify `make test && make c64` remain green.
