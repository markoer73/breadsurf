# BreadSurf 64 Commit Guidelines (`marcommit`)

1. **Never Auto-Commit:** Leave working-tree edits uncommitted until the user explicitly asks to commit (`marcommit`).
2. **Strict Conversation Scope:** Stage only explicit file paths touched in the current conversation (`git add <file1> <file2> ...`). Never run `git add .`, `git add -A`, or `git add -u`. Audit `git diff --cached --name-only` before committing.
3. **Documentation & Markdown Lint:** Update `docs/TASK_QUEUE.md`, `docs/TASK_LOG.md`, `docs/TASK_LEFT_SUMMARY.md`, `docs/RISK-REGISTER.md`, and `README.md` as needed. Escape square brackets (`\[...\]`) on status badges and lint every modified `.md` file with `markdownlint-cli2` (`0` issues required).
4. **Verification Before Commit:** Run `make test && make c64` (and `make smoke` when `c64ermu` is built) and verify the Resident Core stays under its 24.0 KB budget.
5. **Commit Format & Trailer:** Conventional Commits (`feat(breadsurf): ...`, `fix(breadsurf): ...`, `docs(breadsurf): ...`), author `Marco Ermini <marco.ermini.dr@ieee.org>`, and mandatory `Co-authored-by:` trailer matching the agent identity.
