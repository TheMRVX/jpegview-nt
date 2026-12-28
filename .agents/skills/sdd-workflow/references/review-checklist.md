# Pre-Merge Review and Spec-Sync Checklist

1. **Scope Fidelity:** Every changed file maps to a task in `docs/plans/PLAN.md`; zero violations of `Non-Goals`.
2. **AC Coverage:** Every `P0` Acceptance Criterion (including Boundary/Error and Negative cases on critical modules) has a passing named test.
3. **ADR Alignment:** No silent contradictions with accepted files in `docs/decisions/`.
4. **Build and Hygiene:** Project test suite, code linters, and Docs CI (`markdownlint-cli2`, `lychee`) pass with zero warnings.
5. **Upward Spec-Sync:** `docs/specs/`, `docs/architecture/`, and affected user docs (`README.md`/runbooks) are updated in the same PR to match actual implementation.
6. **Plan Archival:** Completed `docs/plans/PLAN.md` is archived to `docs/archive/tracking/YYYY-MM-DD-<slug>.md`.
