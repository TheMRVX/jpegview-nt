---
description: Validate diff against specs, run upward spec-sync, and archive PLAN.md (Phase 6)
---

Activate the `sdd-workflow` skill and execute Phase 6 using `references/review-checklist.md`.

1. Audit the full branch diff against `docs/specs/PRODUCT-SPEC.md`, `docs/specs/TECHNICAL-SPEC.md`, Non-Goals, and `P0` Acceptance Criteria.
2. Perform Upward Spec-Sync: update specs, architecture diagrams, and affected `README.md`/runbooks to match the shipped behavior.
3. Archive `docs/plans/PLAN.md` to `docs/archive/tracking/` and verify all tests and Docs CI checks pass.
