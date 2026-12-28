---
status: accepted
date: 2026-12-28
---

# English Primary (#1) and Japanese Secondary (#2) Language Policy

## Context and Problem Statement

`TheMRVX/jpegview-nt` is forked from `aviscaerulea/jpegview-nt`, which replaced the upstream English `README.md`, `CLAUDE.md`, INI comments, scripts, and new C++ comments with Japanese. For broader international collaboration and consistent agent workflows, contributors need English as the primary language without discarding the existing Japanese documentation and context.

## Decision Drivers

- Keep documentation, INI templates, scripts, and code comments accessible to international contributors and coding agents.
- Preserve existing Japanese fork documentation and explanations rather than deleting upstream fork value.
- Leave all runtime UI translation tables (`src/JPEGView/Config/language/strings_*.txt`) untouched.

## Considered Options

- English primary (#1) with Japanese preserved as secondary (#2)
- Keep Japanese primary (#1) with English secondary (#2)
- Delete all Japanese documentation and comments outright

## Decision Outcome

Chosen option: "English primary (#1) with Japanese preserved as secondary (#2)", because it maximizes contributor clarity and matches `sylikc/jpegview` conventions while retaining Japanese context in `README.ja.md`, `CLAUDE.ja.md`, `src/JPEGView/Config/doc/JPEGView.ja.ini`, and bilingual inline comments.

### Consequences

- Good, because `README.md`, `AGENTS.md`, `docs/`, `JPEGView.ini`, `JPEGView.ini.tpl`, `Taskfile.yml`, and `release.ps1` all default to English.
- Good, because Japanese-speaking users and maintainers retain full reference copies in `README.ja.md`, `CLAUDE.ja.md`, and `doc/JPEGView.ja.ini`.
- Bad, because future changes affecting `JPEGView.ini` or `README.md` require light synchronization with the secondary Japanese references.

### Confirmation

Enforced via PR review, `.agents/skills/sdd-workflow/references/review-checklist.md`, and `AGENTS.md`.

## Pros and Cons of the Options

### English primary (#1) with Japanese preserved as secondary (#2)

- Good, because international onboarding and tooling work seamlessly.
- Good, because no Japanese knowledge from `aviscaerulea/jpegview-nt` is lost.
- Bad, because minor dual-language upkeep applies to top-level docs.

### Keep Japanese primary (#1) with English secondary (#2)

- Good, because zero translation work was required initially.
- Bad, because GitHub's landing `README.md`, default INI, and scripts stayed non-English for international users.

### Delete all Japanese documentation and comments outright

- Good, because only one language needs maintenance.
- Bad, because it violates the repository owner's requirement to preserve secondary references and discards useful fork history.
