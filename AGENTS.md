# Repository Governance

## Overview

- **Project:** `TheMRVX/jpegview-nt` — fast, portable Windows image viewer forked from `aviscaerulea/jpegview-nt` (120 commits ahead of `sylikc/jpegview:master` commit `efd55a1`).
- **Stack:** C++17, Windows 10/11 (x64), Visual Studio 2022 (`v143`) / VS 2026 (`v145`), MSBuild, WTL (`deps/WTL-sf`), Win32/ATL/GDI+/WIC, `/arch:AVX2`, `/MT` CRT, `mimalloc`, `lunasvg`, prebuilt codec DLLs.

## Commands

- **Build (Windows, default `v143`):** `build.bat src\JPEGView.sln Release x64` *(always build the `.sln`, never `JPEGView.vcxproj` directly — `$(SolutionDir)` breaks the post-build event).*
- **Build (Windows, VS 2026 `v145`):** `pwsh -Command "Enable-VSDev; msbuild src/JPEGView.sln /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v145 /t:Rebuild /m:8 /v:minimal /nologo"`
- **Task runner (`go-task`):** `task clean`, `task build`, `task release VERSION=<version>`
- **Linux hygiene / CI checks:**
  - `python3 -m py_compile extras/scripts/*.py`
  - `gitleaks detect --source . --no-git --redact --no-banner`
  - GitHub Actions: `Build x64 (Release)` and `CodeQL` (`c-cpp` on `windows-2022`, `python`/`actions` on `ubuntu-latest`), `Gitleaks`, and `Docs CI` (`markdownlint-cli2` + `lychee`).
- **Unit tests:** `N/A` — no automated C++ unit test suite exists yet; Windows build + CodeQL + manual image-format checks verify changes.

## Architecture Map

- `src/JPEGView/` — Core C++17 WTL application, format wrappers, SIMD pipeline, INI configs, and UI translations (`Config/language/`).
- `src/WICLoader/` — Delay-loaded Windows Imaging Component fallback DLL.
- `extras/scripts/` & `extras/third_party/` — Third-party library build scripts, Python utilities, and source submodules.
- `deps/WTL-sf/` — Windows Template Library git submodule.
- `docs/specs/` — Living specs ([PRODUCT-SPEC.md](docs/specs/PRODUCT-SPEC.md), [TECHNICAL-SPEC.md](docs/specs/TECHNICAL-SPEC.md)).
- `docs/architecture/` — System topology and Mermaid C4 diagrams ([SYSTEM-ARCHITECTURE.md](docs/architecture/SYSTEM-ARCHITECTURE.md)).
- `docs/decisions/` — Immutable MADR v4.0.0 ADRs ([0000](docs/decisions/0000-use-markdown-architectural-decision-records.md) onward).
- `docs/plans/` — Active ephemeral task plan ([PLAN.md](docs/plans/PLAN.md)), archived to `docs/archive/tracking/` after merge.
- `.agents/` — `sdd-workflow` skill, slash workflows (`/specify`, `/plan`, `/implement-task`, `/ship`), and `critical-modules.md` guardrails.

## Code & Git Standards

- **Language Priority (ADR-0001):** English is primary (#1) across docs, INI templates, scripts, and source comments; Japanese is preserved as secondary (#2) (`README.ja.md`, `CLAUDE.ja.md`, `src/JPEGView/Config/doc/JPEGView.ja.ini`, bilingual comments). Never delete UI translations in `src/JPEGView/Config/language/`.
- **Line Endings & Encodings:** Preserve CRLF on Win32 C++, INI, and `CHANGELOG.txt` files; keep `CHANGELOG.txt` additions pure ASCII; verify exact key/value parity when editing `JPEGView.ini` / `JPEGView.ini.tpl`.
- **Security & Library Pins (ADR-0002):** Keep x64 `MAX_IMAGE_PIXELS` at 500M px, SVG `<image>` disabled, `dcraw` disabled on x64, `libpng-apng 1.6.40` / `zlib 1.3`, and check out `brotli v1.2.1` before rebuilding `libjxl` (do not commit the dirty `libjxl` submodule pointer).
- **Commits:** Conventional Commits (`feat:`, `fix:`, `docs:`, `refactor:`, `ci:`, `chore:`).
- **Isolation:** Work on a dedicated feature branch or `git worktree`; never push directly to `master` (protected by repository ruleset).

## Operational Boundaries

### Always do

- Read `docs/decisions/` and relevant `docs/specs/` before proposing architectural changes.
- Follow the `sdd-workflow` skill for non-trivial features or architectural changes.
- Run applicable verification commands above (and wait for Windows CI on C++ changes) before reporting a task complete.
- Re-read `AGENTS.md` and the active task block in `docs/plans/PLAN.md` immediately after any context compaction.

### Ask first

- Modifying `WICLoader` DLL ABIs, INI option semantics/defaults, manifest settings, or bundled third-party DLL versions.
- Adding new external dependencies or altering CI/CD workflows or repository rulesets.
- Deviating from an accepted ADR in `docs/decisions/`.

### Never do

- Commit secrets, tokens, `.env` files, or local build artifacts.
- Edit generated files, vendored submodules (`deps/`, `extras/third_party/`), or prebuilt binaries manually without rebuilding from pinned sources.
- Delete or weaken safety guards, pixel caps, or CI checks to make builds pass.
- Edit or delete accepted ADRs in place (supersede with a new ADR instead).
- Start coding before the user approves the spec/plan gate on medium or large changes.
