---
name: sdd-workflow
description: >
  Spec-Driven Development (SDD) workflow for specifying, clarifying, designing,
  planning, implementing, and validating software changes using Docs-as-Code,
  MADR v4.0.0, and Mermaid C4 diagrams. Use when starting a new project,
  designing a feature, writing specs/ADRs/plans, or executing multi-step coding tasks.
---

# Spec-Driven Development Workflow

Treat specifications in `docs/` as the Single Source of Truth and code as a downstream artifact. Never mix enduring system behavior (Specs) with ephemeral execution steps (`PLAN.md`).

## Step 0: Right-Sizing (Choose Track First)

- **Small fix (1 file / clear bug):** Skip Phases 1–4. Go straight to Phase 5 (Implement) -> Phase 6 (Validate & Ship).
- **Medium feature (multi-module in existing repo):** Run Doc-First Check -> Compact Specify (`EXTEND` existing spec) -> Tasks -> Implement -> Validate & Spec-Sync.
- **New project or major subsystem (driver, service, protocol):** Run all phases (0 to 6) with explicit user approval between phases.

## Gated 7-Phase Lifecycle

### Phase 0: Constitution (Once per repo)

- Ensure root `AGENTS.md` exists (<200 lines) with build/test commands, architecture map, and 3-tier boundaries.
- Ensure `docs/decisions/` exists for MADR v4.0.0 records.

### Phase 1: Doc-First Check & Specify (Read-only dialog -> Spec)

- **Mandatory:** Read `references/doc-first.md` and execute the 5-question checklist before writing any new file. In brownfield repos (for example, existing `PRD/SRS/SAD` or `MVP_TASK_PLAN.md`), bias toward `EXTEND` in place over `NEW`.
- Draft or extend `docs/specs/PRODUCT-SPEC.md` using `references/templates.md`: observable outcomes, user flows, testable Acceptance Criteria, and explicit **Non-Goals**. Exclude implementation syntax.
- **Gate:** Wait for user approval of scope and Non-Goals.

### Phase 2: Clarify (Audit against codebase)

- Scan existing codebase and ADRs against the spec.
- Infer everything deterministically possible and list explicit assumptions.
- Ask the user ONLY material questions covering ambiguities, edge cases, non-happy paths, security boundaries, and dependency conflicts.
- **Gate:** Zero blocking open questions remain.

### Phase 3: Technical Design & ADRs

- Draft or extend `docs/specs/TECHNICAL-SPEC.md` (and an integration spec if external APIs or OS contracts exist) using `references/templates.md`.
- Model architecture with **Mermaid.js C4 diagrams** embedded in `docs/architecture/SYSTEM-ARCHITECTURE.md` (no binary-only diagrams).
- Evaluate at least 2 genuine alternatives for every real architectural choice (or explicitly state why none exists).
- Record each significant decision as an immutable file in `docs/decisions/NNNN-kebab-title.md` using MADR v4.0.0.
- **Trigger rule for AC-ID table:** Mandatory whenever the change touches `unsafe`, OS drivers, network protocols, auth/security, or billing/state integrity.
- **Gate:** User approves architecture, contracts, and ADRs.

### Phase 4: Task Decomposition (`PLAN.md`)

- Break the approved specs into `docs/plans/PLAN.md` using INVEST work units and MoSCoW tags (`Must`/`Should`/`Could`/`Won't`).
- Each task must fit in a single fresh context window and contain: `- [ ]` checkbox, exact file paths, acceptance check, and terminal verification command.
- Include explicit documentation tasks (affected pages + audience) instead of a vague "update docs" item.
- **Gate:** User approves `docs/plans/PLAN.md`.

### Phase 5: Isolated Task-by-Task Implementation

- Work in an isolated `git worktree` and dedicated branch.
- Execute **one task per clean session** with only `AGENTS.md`, the relevant spec section, and the target task loaded.
- Write or update tests from the Acceptance Criteria (before or alongside code), run verification commands, and mark `- [x]` in `docs/plans/PLAN.md`.
- **Spec-Sync Rule:** If requirements change mid-implementation, pause coding, update the spec first, then re-sync the plan and code.
- **Post-Compaction Rule:** If context compaction occurs, immediately re-read `AGENTS.md` and the active task block before editing more files.

### Phase 6: Validate, Upward Spec-Sync & Ship

- Run all automated checks (tests, linters, and Docs CI).
- Run `references/review-checklist.md` in a fresh review pass comparing the git diff strictly against Acceptance Criteria and Non-Goals.
- **Upward Spec-Sync (Mandatory before merge):** Reconcile `docs/specs/`, `docs/architecture/`, and `README.md`/runbooks in the same PR so living docs match what was actually shipped.
- Move completed `docs/plans/PLAN.md` to `docs/archive/tracking/YYYY-MM-DD-<slug>.md` and prepare for Squash-Merge.
