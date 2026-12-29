# Plan: Upstream Stabilization & Integration Roadmap

- **Specs:** [PRODUCT-SPEC.md](../specs/PRODUCT-SPEC.md), [TECHNICAL-SPEC.md](../specs/TECHNICAL-SPEC.md)
- **Branch / Worktree:** `docs/archive-wave-1-2-plan` (`D-02`; Wave 1 & Wave 2 archived)
- **Completed Waves Archive:** [2026-12-29-wave-1-2-stabilization-and-ports.md](../archive/tracking/2026-12-29-wave-1-2-stabilization-and-ports.md)

## Completed Waves (Archived)

- [x] **Wave 1 (`T-01`–`T-04`, `D-01`)** — Modernized CI onto `windows-2022` (PR `#26`), ported upstream EXIF/large-image/WIC/ICO/WMF/EMF/HIF/Dutch fixes (PR `#27`), resolved all 16 CodeQL alerts (PR `#29`), and completed EXIF IFD0/mirror, `MAX_PATH` audit, and `zh-tw` refresh (PR `#30`, closing `#3`, `#4`, `#11`, `#14`, `#15`).
- [x] **Wave 2 (`T-05`, `T-06a`, `T-06b`, `T-07`)** — Single-pass `FileList` + `LoopSubFolders` (PR `#31`, `#5`, `#10`), shutdown/alpha/DPI/wallpaper/INI fixes (PR `#33`, `#6`–`#9`), ICC color/APNG/flicker fixes (PR `#34`, `#12`, `#13`), JPEG quality & subsampling preservation (PR `#35`, `#16`), self-contained DDS format support (PR `#36`, `#17`), headless `/converttojpeg` CLI mode (PR `#37`, `#19`), Windows 10/11 dark mode/Mica/transparent title bar (PR `#38`, `#20`), and rebuilt `libjxl 0.12.0` + `brotli 1.2.1` x64 encoder/decoder binaries + JXL write & lossless JPEG-to-JXL transcode (PRs `#39`–`#41`, `#18`).

See [2026-12-29-wave-1-2-stabilization-and-ports.md](../archive/tracking/2026-12-29-wave-1-2-stabilization-and-ports.md) for full task records, merged PRs, and `AC-12-*` through `AC-20-*` acceptance criteria tables.

## Wave 3 — Backlog & Exploratory Roadmap

- [ ] **T-08: Evaluate Wave 3 UX pack and exploratory items** (Issues `#21`–`#25`)
  - **Priority:** Won't (this cycle)
  - **Files:** To be scoped via `/specify` when prioritized
  - **Scope:** UX pack (`#21`), ARM64 (`#22`; non-AVX2 x64 resolved via ADR-0005), archives (`#23`), HDR (`#24`), niche formats (`#25`).
  - **Verify:** Individual spec + ADR approval prior to implementation.

## Documentation Tasks

- [x] **D-01:** Update `docs/specs/TECHNICAL-SPEC.md`, `docs/plans/PLAN.md`, and `CHANGELOG.txt` to reflect Wave 1 completion.
- [x] **D-02:** Archive completed Wave 1 & Wave 2 plans to [docs/archive/tracking/2026-12-29-wave-1-2-stabilization-and-ports.md](../archive/tracking/2026-12-29-wave-1-2-stabilization-and-ports.md).
