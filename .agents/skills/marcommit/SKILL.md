---
name: marcommit
description: "Checkpoint and commit workflow: create corresponding documentation and complete TASK files, lint all created/modified Markdown files before commit, update README.md if user-visible surface changed, verify REPO_BEST_PRACTICES.md and COMMIT_GUIDELINES.md/CODE_STYLE.md/HEADERS_CONVENTIONS.md (if present), stage and commit ONLY the current conversation/agent's changes, reconcile any branch to main and delete it, and push."
---

# Commit Workflow (`marcommit`)

Checkpoint here for the moment and execute the `marcommit` workflow for the current conversation/agent session.

## Core Rules

- **Strict Conversation & Agent Isolation**: Commit **ONLY** the changes done by this conversation/agent and **DO NOT** commit the work of other conversations or agents (even if made by the same agent identity in another session).
- **Do Not Ask Which Files to Commit**: Determine the file list automatically from the files actually created or modified in this conversation.
- **Documentation & TASK Files Included in Commit**: Create all the corresponding documentation, including completing the TASK files (`docs/TASK_QUEUE.md`, `docs/TASK_LOG.md`, and removing completed tasks from `docs/TASK_LEFT_SUMMARY.md`, if present) as required — any update needs to be included in the commit. Ensure all markdown files strictly fulfill Markdown specifications properly, especially escaping square brackets (`\[...\]`).
- **Markdown Linting Before Commit (Mandatory)**: Lint every `.md` file created or modified in the current conversation (including docs, `README.md`, and TASK files) before staging/committing using `markdownlint-cli2 <md-files...>` (or `markdownlint <md-files...>`, honoring `.markdownlint.json` if present) and resolve all reported errors (`0` issues required).
- **`README.md` Updates**: Describe the tasks concisely in `README.md` if required — e.g., if user-visible surface, controls, CLI options, or features changed — and include that update in the commit.
- **Repository Standards**: Follow `REPO_BEST_PRACTICES.md` and other relevant files if present (`docs/skills/COMMIT_GUIDELINES.md`, `docs/skills/CODE_STYLE.md`, `docs/skills/HEADERS_CONVENTIONS.md`, `docs/HEADERS_CONVENTIONS.md`; otherwise ignore them if absent).
- **Branch Reconciliation**: If you have branched, reconcile the branch to `main` and delete this branch (unless an unresolvable overlapping conflict with another agent's uncommitted work requires isolating on a dedicated `<agent>/<topic>` branch).
- **Never Commit**: ROMs, copyrighted media, build artifacts (`build/`, `builds/`), test logs/traces, local configs, or credentials.

## Steps

1. **Checkpoint & Verify Standards**:
   - Inspect `git status`, `git branch`, `git diff`, and `git diff --cached`.
   - Verify compliance with `REPO_BEST_PRACTICES.md` and, if present, `docs/skills/COMMIT_GUIDELINES.md`, `docs/skills/CODE_STYLE.md`, and `docs/skills/HEADERS_CONVENTIONS.md` (`docs/HEADERS_CONVENTIONS.md`).
2. **Build & Filter the Session File List**:
   - Collect the exact files created or modified in the current conversation.
   - Filter against `git status` and drop anything clean, unrelated (belonging to other conversations/agents), generated, or sensitive.
3. **Complete Documentation, TASK Files & `README.md`**:
   - Create/update all corresponding documentation for your task.
   - Complete the task entry in `docs/TASK_QUEUE.md` and `docs/TASK_LOG.md` (and remove completed tasks from `docs/TASK_LEFT_SUMMARY.md`) if present and applicable to this conversation's task, escaping square brackets (`\[...\]`).
   - Update `README.md` concisely if user-visible surface changed.
   - Lint all created or modified `.md` files with `markdownlint-cli2 <md-files...>` (or `markdownlint`, respecting `.markdownlint.json` if present) and fix all reported issues before staging.
   - Include all documentation and task updates in the commit.
4. **Stage Explicit File Paths Only**:
   - NEVER run `git add .`, `git add -A`, or `git add -u`.
   - Run `git add <file1> <file2> ...` with explicit paths only.
   - Run `git diff --cached --name-only` to verify that strictly zero files outside this conversation's task are staged.
5. **Reconcile Branch to `main`**:
   - If on a feature/topic branch, reconcile the branch to `main` and delete the branch (unless blocked by an overlapping conflict with another agent's in-flight edits).
6. **Commit with Author & Mandatory `Co-authored-by:` Trailer**:
   - Use a Conventional Commit prefix (`feat:`, `fix:`, `docs:`, `refactor:`, `test:`, `chore:`) and a concise subject under 72 characters.
   - Author: `Marco Ermini <marco.ermini.dr@ieee.org>`
   - Append the `Co-authored-by:` trailer matching your actual agent identity after a blank line:
     - `Co-authored-by: Antigravity <antigravity@google.com>`
     - `Co-authored-by: Gemini <gemini@google.com>`
     - `Co-authored-by: Claude <claude@anthropic.com>`
     - `Co-authored-by: Codex <codex@openai.com>`
     - `Co-authored-by: OpenCode using <Model Name> <opencode@anomalyco.com>`
7. **Push**:
   - Push to `main` (if rejected, `git pull --rebase`, verify, and push again).
8. **Final Report**:
   - Report the commit hash, commit message, branch/push destination, and any intentionally excluded files belonging to other conversations/agents.
