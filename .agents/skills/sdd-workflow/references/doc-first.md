# Doc-First Pre-Generation Checklist

Run these 5 checks before creating or editing any specification or design document:

1. **Inventory Overlap:** List existing docs and ADRs (`docs/decisions/`) covering this domain with exact `file:line` references.
2. **Reuse / Extend / New:** Classify every section (`Architecture`, `Data Model`, `Contracts`, `Security`, `Rollout`) as `REUSE`, `EXTEND`, or `NEW`. Default to `EXTEND` in place; never create parallel `*-v2.md` files or append `## Update` blocks.
3. **Respect ADR Immutability:** Never edit or strike through accepted ADRs. Mark the old ADR `status: superseded by ADR-NNNN` and create a new ADR referencing it.
4. **Preserve Stable Boundaries:** List existing module names, schemas, CLI flags, or interfaces that must stay backward-compatible.
5. **Downstream Impact:** List downstream docs (`README.md`, runbooks, API specs, test plans) that must be updated in the same PR.

If contradictory docs or duplicate design files exist, stop and report drift to the user before generating new content.
