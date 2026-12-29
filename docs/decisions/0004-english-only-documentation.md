---
status: accepted
date: 2026-12-28
supersedes: 0001-english-primary-japanese-secondary-language-policy.md
---

# English-Only Documentation Policy

## Context and Problem Statement

ADR-0001 preserved Japanese documentation files (`README.ja.md`, `CLAUDE.ja.md`, `src/JPEGView/Config/doc/JPEGView.ja.ini`) as secondary (#2) references alongside English. In practice, secondary documentation quickly drifted out of sync with English updates (such as the rewritten `README.md`, updated language counts, and license notice changes). Legacy Russian and Ukrainian docs (`HowToInstall_ru.txt`, `readme_ru.html`, `readme_uk.html`, `KeyMap-README_ru.html`) were also still present in the tree.

## Decision Drivers

- Maintain a single, accurate set of documentation without translation drift.
- Keep all runtime UI localization tables (`src/JPEGView/Config/language/strings_*.txt`) intact.

## Considered Options

- Keep secondary non-English documentation and synchronize it manually
- Remove all non-English documentation files and maintain English-only docs

## Decision Outcome

Chosen option: "Remove all non-English documentation files and maintain English-only docs", because the repository owner prefers a single English documentation set rather than maintaining stale translations.

Removed files:

- `README.ja.md`
- `CLAUDE.ja.md`
- `HowToInstall_ru.txt`
- `src/JPEGView/Config/doc/JPEGView.ja.ini`
- `src/JPEGView/Config/doc/KeyMap-README_ru.html`
- `src/JPEGView/Config/doc/readme_ru.html`
- `src/JPEGView/Config/doc/readme_uk.html`

Runtime UI translations under `src/JPEGView/Config/language/` are explicitly preserved.

### Consequences

- Good, because documentation changes only need to be made once in `README.md`, `CLAUDE.md`, `JPEGView.ini`, and `docs/`.
- Bad, because users who prefer Japanese, Russian, or Ukrainian standalone documentation no longer have those reference files in the repository.
