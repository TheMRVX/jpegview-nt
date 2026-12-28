# Standard Specification Templates

## 1. Document YAML Frontmatter (All Docs)

```yaml
---
title: "<Document Title>"
status: draft # draft | in-review | approved | implemented | superseded
owner: "<name>"
last_updated: YYYY-MM-DD
related_specs: []
---
```

## 2. PRODUCT-SPEC.md

```markdown
---
title: "<Feature or Product Name> — Product Specification"
status: draft
owner: "<name>"
last_updated: YYYY-MM-DD
related_specs: []
---

# <Feature or Product Name> — Product Specification

## Context and Problem Statement

<Concrete evidence of the problem being solved.>

## Goals

- <Measurable, observable outcome 1 (no implementation details)>
- <Measurable, observable outcome 2>

## Non-Goals

- <Explicitly out-of-scope behavior 1>
- <Explicitly out-of-scope behavior 2>

## User Journeys

1. <Step-by-step observable behavior>

## Acceptance Criteria

- <Testable, mechanical condition>
```

## 3. TECHNICAL-SPEC.md (Design Doc / arc42-aligned)

```markdown
---
title: "<Feature or System Name> — Technical Specification"
status: draft
owner: "<name>"
last_updated: YYYY-MM-DD
related_specs:
  - docs/specs/PRODUCT-SPEC.md
---

# <Feature or System Name> — Technical Specification

## 1. Overview and Context

Link to `docs/specs/PRODUCT-SPEC.md` instead of duplicating product requirements.

## 2. Goals and Non-Goals

- **Technical Goals:** <Constraints, SLAs, invariants>
- **Technical Non-Goals:** <Deliberately excluded architectural scope>

## 3. Architecture and C4 Diagrams

Reference `docs/architecture/SYSTEM-ARCHITECTURE.md` or embed focused Mermaid C4 diagrams here, plus a component table (`New` vs `Existing`).

## 4. Data Model and Interface Contracts

Schemas, migrations, API/IPC/wire protocol definitions, and explicit error codes.

## 5. Capacity and Performance

Back-of-envelope math for expected load, memory, storage, and worst-case latency budgets.

## 6. Cross-Cutting Concerns

Security, privacy, observability (logs/metrics), and failure recovery modes.

## 7. Alternatives Considered

Evaluate at least 2 genuine options (one simpler/cheaper, one more ambitious) with honest pros, cons, and decision rationale. Link formal ADRs in `docs/decisions/`.

## 8. Migration, Rollout, and Rollback

Step-by-step release and reversal plan. Mark inapplicable sections `N/A — <1-line reason>` instead of writing filler.
```

## 4. Critical Module AC-ID Table

```markdown
| AC-ID | Priority | Type | Condition (Given / When) | Expected Result (Observable) | Verification (Named Test) |
| --- | --- | --- | --- | --- | --- |
| AC-001 | P0 | Happy | ... | ... | `cargo test ...` |
| AC-002 | P0 | Boundary/Error | ... | Specific error code / state | `cargo test ...` |
| AC-003 | P1 | Negative | ... | Forbidden behavior is absent | `cargo test ...` |
```

## 5. MADR v4.0.0 (`docs/decisions/NNNN-kebab-title.md`)

```markdown
---
status: proposed # proposed | rejected | accepted | deprecated | superseded by ADR-NNNN
date: YYYY-MM-DD
---

# <Short title: problem solved and solution chosen>

## Context and Problem Statement

<2–3 sentences describing the problem and constraints.>

## Decision Drivers

- <Driver 1>
- <Driver 2>

## Considered Options

- <Option 1>
- <Option 2>

## Decision Outcome

Chosen option: "<Option 1>", because <explicit justification>.

### Consequences

- Good, because <positive outcome>
- Bad, because <trade-off or accepted debt>

### Confirmation

<How compliance is verified: code review, automated test, linter, or CI check.>

## Pros and Cons of the Options

### <Option 1>

- Good, because ...
- Bad, because ...

### <Option 2>

- Good, because ...
- Bad, because ...
```

## 6. PLAN.md (`docs/plans/PLAN.md`)

```markdown
# Plan: <Feature Name>

- **Specs:** `docs/specs/PRODUCT-SPEC.md`, `docs/specs/TECHNICAL-SPEC.md`
- **Branch / Worktree:** `<branch-name>`

## Wave 1 (Must Have)

- [ ] **T-01: <Actionable single-session title>**
  - **Priority:** Must
  - **Files:** `path/to/file1`, `path/to/file2`
  - **Scope:** Concrete behavior to implement (reference AC-IDs if applicable).
  - **Verify:** `<exact terminal test & lint command>`

## Documentation Tasks

- [ ] **D-01:** Update `<exact file>` for `<audience>` reflecting `<specific change>`.
```
