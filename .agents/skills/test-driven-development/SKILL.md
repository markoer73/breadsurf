---
name: test-driven-development
description: "Use before writing production code in BreadSurf 64: enforces dual-target TDD (fast host C unit & STRIDE abuse-case tests via `make test`, real 6502 `cc65` cross-compile & 24 KB core budget gate via `make c64`, and headless `c64ermu` smoke verification via `make smoke`)."
---

# Test-Driven Development (TDD) for BreadSurf 64

See [`../../../docs/skills/TEST-DRIVEN-DEVELOPMENT.md`](../../../docs/skills/TEST-DRIVEN-DEVELOPMENT.md) for the full dual-target workflow.

## The Iron Law

```text
NO PRODUCTION CODE WITHOUT A FAILING TEST FIRST
```

1. **Threat-Modeling Step First:** For any parser, URL/protocol handler, memory boundary, or disk transfer, run STRIDE against [`../../../docs/skills/THREAT_SECURITY_MODEL.md`](../../../docs/skills/THREAT_SECURITY_MODEL.md) and write the abuse case as the **first RED test**.
2. **RED:** Write the minimal failing test in `tests/test_<module>.c` and run `make test` to observe it fail.
3. **GREEN:** Implement minimal portable C (`-std=c99` + `cl65 -t c64`) to pass `make test` and `make c64` (`<= 24,576 B` core budget).
4. **VERIFY:** Run `make smoke` against `c64ermu` to confirm real 6502 boot and zero CPU JAM.
