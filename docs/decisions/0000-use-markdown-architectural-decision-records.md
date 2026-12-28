---
status: accepted
date: 2026-12-28
---

# Use Markdown Architectural Decision Records (MADR v4.0.0)

## Context and Problem Statement

Architectural decisions made during design discussions, upstream fork syncs, and AI-assisted coding sessions are quickly lost if left in chat logs or pull request comments. We need a lightweight, version-controlled, machine-readable format to capture decisions alongside source code.

## Decision Drivers

- Plain-text Markdown stored in Git under `docs/decisions/`
- Easy for both human engineers and coding agents to parse and audit
- Immutable historical record preventing agents from re-proposing rejected architectures

## Considered Options

- MADR v4.0.0 (Markdown Architectural Decision Records)
- Michael Nygard's minimal ADR template
- Informal notes in `README.md` or issue comments

## Decision Outcome

Chosen option: "MADR v4.0.0", because it provides explicit decision drivers, considered options, consequences, and confirmation checks while remaining concise and widely supported by Docs-as-Code tooling.

### Consequences

- Good, because every significant architectural choice records rejected alternatives and trade-offs.
- Good, because accepted ADRs are append-only (`superseded by ADR-NNNN`), preserving historical rationale.
- Bad, because authors must spend a few extra minutes writing an ADR for major decisions.

### Confirmation

Verified during Phase 3 design reviews and Phase 6 pre-merge checks (`.agents/skills/sdd-workflow/references/review-checklist.md`) alongside automated Markdown linting in `.github/workflows/docs-ci.yml`.
