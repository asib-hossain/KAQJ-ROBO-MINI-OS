# AGENTS.md — Permanent AI Agent Rules

## 1. Read this file first

Every AI coding agent must read this file before creating, editing, reviewing, or updating any file in this repository. These rules are permanent and apply to all future tasks, not only the task that created them.

## 2. Official brand identity (permanent rule)

- The official brand name is **`OOFROBOT`**.
- `KAQJ ROBO` is the previous brand name and must not be used as the current public-facing brand.
- The exact spelling is `OOFROBOT` — one word, no space, no hyphen. Never write `OFFROBOT`, `OOF ROBOT`, `OofRobot`, `OOF-ROBOT` or any other variation.
- `QUBI` is an existing robot model name. Do not rename QUBI or any other robot model without explicit Owner approval.
- All newly written user-facing content must use `OOFROBOT`.

## 3. Mandatory steps before editing a file

Before editing any file, the agent must:

1. Inspect the existing file and relevant surrounding code.
2. Identify outdated public-facing `KAQJ ROBO` references.
3. Replace outdated brand references with `OOFROBOT` where appropriate.
4. Ensure all newly written content uses `OOFROBOT`.
5. Check related documentation, UI labels, comments, examples, and configuration where relevant.
6. Avoid introducing new outdated brand references.

## 4. Technical safety — never blind search-and-replace

Not every occurrence of `KAQJ` or `KAQJ ROBO` is a brand display reference. Do NOT perform blind global search-and-replace. Never change the following simply because they contain `KAQJ`:

- Firmware compatibility identifiers; device IDs and hardware profile IDs
- Serial command protocols and command names (robot ↔ host compatibility)
- Database table and column names; migration history and migration filenames
- API routes and backward-compatibility paths
- Environment variable names and secrets
- Authentication and authorization logic
- OAuth callback URLs and provider configuration
- GitHub Actions workflow identifiers
- Existing user records and audit history
- Package names and import paths
- Repository names (e.g. `OOFROBOT`, legacy `kaqj-qubi`)
- Historical documentation and test records describing previous versions

If a technical identifier genuinely needs renaming, document the reason and propose a safe, separately reviewed migration. Do not execute it without approval.

## 5. Future file update policy

- If an agent later opens an old file and finds `KAQJ ROBO` in a public-facing brand context, it must use `OOFROBOT` when updating that content.
- Do not unnecessarily modify unrelated files just to replace historical references.
- New files must use `OOFROBOT` from the beginning.

## 6. Repository-specific notes (robot OS & firmware)

- This repository (`OOFROBOT-MINI-OS`, renamed by the Owner from `KAQJ-ROBO-MINI-OS`) holds the robot OS/firmware for the QUBI AI companion robot. `QUBI` is a robot model name and must not be renamed without explicit Owner approval.
- The test sketches on `main` (`tests/test-005-serial-emotion-control/sketch.ino`, `tests/test-006-qubi-action-command-system/sketch.ino`) print serial banners containing `KAQJ QUBI ...`. They are historical firmware test records; do not rewrite them just for branding. Any new firmware content that states the brand must use `OOFROBOT` while keeping the model name `QUBI` unchanged.
- Hardware profile IDs, device IDs and firmware compatibility identifiers must never be renamed for branding reasons.
- Repository names may change again; always verify repository identity (remotes, default branch) before assuming names or URLs.

## 7. Validation checklist before finishing any task

- [ ] No new `KAQJ ROBO` public-facing brand references were introduced.
- [ ] All new user-facing content uses the exact spelling `OOFROBOT`.
- [ ] Robot model name (`QUBI`) was not renamed.
- [ ] Technical identifiers listed in Section 4 were preserved (serial protocols, IDs, compatibility identifiers).
- [ ] Files touched in the task were searched for `KAQJ ROBO`; every remaining hit is intentional (technical identifier or historical test record) and noted in the task summary or PR description.
- [ ] Nothing in the change contradicts `docs/BRAND-NAMING.md`.

## 8. Reference

- Full brand guide: `docs/BRAND-NAMING.md`.
