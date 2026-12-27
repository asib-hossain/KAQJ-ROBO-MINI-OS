# Brand Naming Guide — OOFROBOT

This document is the brand reference for this repository (robot OS & firmware). The enforceable agent rules live in the root [`AGENTS.md`](../AGENTS.md); every AI coding agent must read `AGENTS.md` before working in this repository.

## 1. Official brand identity

| Item | Value |
| --- | --- |
| Official brand | `OOFROBOT` |
| Previous brand | `KAQJ ROBO` (retired; must not be used as the current public-facing brand) |
| Exact spelling | `OOFROBOT` — one word, no space, no hyphen |
| Forbidden variations | `OFFROBOT`, `OOF ROBOT`, `OofRobot`, `OOF-ROBOT`, etc. |
| Robot model name | `QUBI` — unchanged unless the Owner approves a rename |

## 2. Naming rules

### New products and robot models

- Robot model names are separate marks from the brand. Do not rename `QUBI` or any other robot model without explicit Owner approval.
- New product or model names require Owner approval before being introduced. An approved model is written as `OOFROBOT <Model>` only after the Owner approves that pattern.

### UI labels, documentation, and firmware

- Every new user-facing string — boot screens, display text, serial banners, documentation, README content — must use `OOFROBOT` with the exact spelling.
- When editing an old file for any reason, replace `KAQJ ROBO` in public-facing brand contexts with `OOFROBOT` as part of that edit. Do not modify unrelated files just to replace historical references.

### Technical identifiers (preserve — no blind rename)

Never change these simply because they contain `KAQJ`; renaming one requires a separately reviewed, approved migration:

- Firmware compatibility identifiers, device IDs, hardware profile IDs
- Serial command protocols and command names (robot ↔ host compatibility)
- Database table and column names; migration history and migration filenames
- API routes and backward-compatibility paths
- Environment variable names and secrets
- Authentication and authorization logic
- OAuth callback URLs and provider configuration
- GitHub Actions workflow identifiers
- Existing user records and audit history
- Package names and import paths
- Repository names (`OOFROBOT`, `OOFROBOT-MINI-OS`, legacy `kaqj-qubi`)
- Historical documentation and test records describing previous versions

## 3. Known legacy references on `main` (inventory, 2026-12-26)

Collected during the OOFROBOT brand-rules task. Verify before acting — the codebase changes over time.

| Location | Kind | Handling |
| --- | --- | --- |
| `tests/test-005-serial-emotion-control/sketch.ino` — serial banner `KAQJ QUBI Face Engine Ready!` | Firmware test record | Preserve; do not rewrite for branding alone. New firmware brand text uses `OOFROBOT` (model name `QUBI` kept). |
| `tests/test-006-qubi-action-command-system/sketch.ino` — serial banner `KAQJ QUBI Test 006 Ready!` | Firmware test record | Same handling as above. |
| GitHub repository description (Owner-managed metadata) | Repo metadata | Managed by the Owner outside the repository; not changed by automated branding tasks. |
| Robot model name `QUBI` (repo description, test sketches) | Robot model name | Keep until the Owner approves a model-name migration. |

## 4. Verification checklist for future agents

1. Search the files you touched for `KAQJ ROBO` and `KAQJ`.
2. Classify every hit: public-facing brand display → replace with `OOFROBOT`; technical identifier, serial protocol token or historical test record → preserve and mention it in the task summary or PR description.
3. Confirm all new content spells the brand exactly `OOFROBOT`.
4. Confirm the robot model name (`QUBI`) was not renamed.
5. Confirm no technical identifier was renamed without an approved migration.

## 5. History

- Before 2026-12-26 the brand was `KAQJ ROBO` and the repositories were named `KAQJ-ROBO` (website) and `KAQJ-ROBO-MINI-OS` (robot OS/firmware).
- The Owner renamed the repositories to `OOFROBOT` and `OOFROBOT-MINI-OS` and adopted `OOFROBOT` as the official brand. `QUBI` remains an existing robot model name and keeps its current naming.
