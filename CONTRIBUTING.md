# Contributing to JPEGView-nt

Thank you for helping improve JPEGView-nt. Contributions of all kinds are
welcome — bug reports, feature proposals, C++17 fixes, UI translations, and
documentation improvements.

Before participating, please read the [Code of Conduct](CODE_OF_CONDUCT.md) and
[Security Policy](SECURITY.md). For usage questions and troubleshooting, see
[SUPPORT.md](SUPPORT.md).

## Before Opening an Issue or Pull Request

- Search existing [Issues](https://github.com/TheMRVX/jpegview-nt/issues) and
  [Discussions](https://github.com/TheMRVX/jpegview-nt/discussions) to avoid
  duplicates.
- Use the provided issue templates so maintainers have the context needed to
  reproduce or evaluate your report.
- **Never report security vulnerabilities in public issues or discussions.**
  Follow [SECURITY.md](SECURITY.md) instead.
- For medium or large features, INI changes, DLL updates, or architectural
  proposals, read [docs/specs/TECHNICAL-SPEC.md](docs/specs/TECHNICAL-SPEC.md)
  and [docs/decisions/](docs/decisions/) first, and open an issue to align on
  scope before investing in a large diff.

## Development Setup and Building

JPEGView-nt is a native Windows C++17 application (`x64` only) built with WTL,
Win32/ATL, GDI+, WIC, `mimalloc`, and bundled codec libraries.

### Prerequisites (Windows)

- 64-bit Windows 10 or Windows 11
- Visual Studio 2022 (`v143` toolset, Desktop development with C++) or Visual
  Studio 2026 (`v145` toolset)
- Git (for cloning and initializing `deps/WTL-sf`)
- Optional: [go-task](https://taskfile.dev/) for `Taskfile.yml` shortcuts

### Clone and Build

Initialize the WTL submodule (third-party codec submodules under
`extras/third_party/` are only required when rebuilding prebuilt DLLs):

```bat
git submodule update --init deps/WTL-sf
```

Build `Release|x64` with Visual Studio 2022 (`v143`):

```bat
build.bat src\JPEGView.sln Release x64
```

Or with Visual Studio 2026 (`v145`) from PowerShell:

```powershell
msbuild src/JPEGView.sln /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v145 /t:Rebuild /m:8 /v:minimal /nologo
```

If you use `go-task`:

```powershell
task clean
task build
```

**Important:** Always build `src\JPEGView.sln`, never `JPEGView.vcxproj`
directly — building the `.vcxproj` standalone leaves `$(SolutionDir)` unset and
breaks the post-build event.

### Verification and CI Checks

There is no automated C++ unit test suite yet. Before opening or finalizing a
pull request:

- Verify a clean `Release|x64` build locally on Windows (or via the PR's
  `Build x64 (Release)` and `CodeQL` GitHub Actions workflows).
- Manually test affected image formats, CLI modes (`/converttojpeg`), zoom/pan,
  or UI interactions, and record what you tested in the PR description.
- Preserve the universal x64 SSE2 baseline with runtime AVX2 dispatch
  ([ADR-0005](docs/decisions/0005-universal-x64-sse2-baseline-with-runtime-avx2-dispatch.md)).
- When modifying Python helper scripts or Markdown documentation, run the
  cross-platform hygiene checks locally if available:

```bash
python3 -m py_compile extras/scripts/*.py
gitleaks detect --source . --no-git --redact --no-banner
markdownlint-cli2 "*.md" "docs/**/*.md" ".agents/**/*.md"
lychee --config .lychee.toml "*.md" "docs/**/*.md" ".agents/**/*.md"
```

## Project Conventions

- **Branching:** Base your work on the latest `main` and open a pull request
  from a dedicated feature branch. Direct pushes to `main` are blocked by
  branch protection.
- **Commit messages:** Follow
  [Conventional Commits](https://www.conventionalcommits.org/en/v1.0.0/)
  (`feat:`, `fix:`, `docs:`, `refactor:`, `ci:`, `chore:`), for example
  `fix(avif): handle 16-bit alpha channel alignment`.
- **English-only documentation ([ADR-0004](docs/decisions/0004-english-only-documentation.md)):**
  Keep repository documentation, INI templates, and scripts in English. Do not
  add standalone non-English documentation files, and never delete runtime UI
  translations under `src/JPEGView/Config/language/`.
- **Line endings and encodings:**
  - Preserve **CRLF** on Win32 C++ sources, INI files, and `CHANGELOG.txt`.
  - Keep `CHANGELOG.txt` additions pure **ASCII**.
  - Maintain key/value parity between `src/JPEGView/Config/JPEGView.ini` and
    `src/JPEGView/Config/JPEGView.ini.tpl` (where `.tpl` omits `StoreToEXEPath`).
- **Focused diffs:** Avoid mixing unrelated formatting sweeps with functional
  changes. Never commit build artifacts (`bin/`, `obj/`), secrets, or manual
  edits to vendored submodules (`deps/`, `extras/third_party/`).
- **ADRs are immutable:** Never edit or delete accepted ADRs in
  [docs/decisions/](docs/decisions/) in place; propose a superseding ADR if an
  architectural decision needs to change.

## Security-Sensitive and Critical Module Changes

Extra care is required when modifying untrusted-image parsers, metadata/EXIF
readers, ICC color management, SIMD filters, thread pools, `MaxImageDef.h`,
`WICLoader`, or bundled codec DLLs:

- Preserve all safety invariants in
  [ADR-0002](docs/decisions/0002-x64-avx2-500m-pixel-cap-and-bundled-library-constraints.md)
  (x64 `MAX_IMAGE_PIXELS` 500M px cap, SVG `<image>` sanitization, `dcraw`
  disabled on x64, `libpng-apng 1.6.40` / `zlib 1.3` pins, and `brotli v1.2.1`
  when rebuilding `libjxl` — do not commit a dirty `libjxl` submodule pointer).
- Document buffer-bounds invariants, allocation ownership boundaries,
  `setjmp`/`longjmp` or SEH constraints, and SIMD alignment assumptions inline.
- Do not change `WICLoader` DLL ABIs, INI defaults/semantics, manifest
  settings, or bundled third-party DLL versions without prior discussion and a
  corresponding update to [docs/specs/TECHNICAL-SPEC.md](docs/specs/TECHNICAL-SPEC.md).
- See [.agents/rules/critical-modules.md](.agents/rules/critical-modules.md)
  for the full critical-module checklist.

## Contributing UI Translations

Runtime UI translations live in `src/JPEGView/Config/language/strings_*.txt`.
To improve or add a translation:

- Edit the relevant `strings_<lang>.txt` file using **UTF-8 without BOM**.
- Keep the tab-separated `English key<TAB>Translated value` format intact.
- Preserve format placeholders such as `%s`, `%d`, and keyboard accelerator
  markers (`&`).
- Do not translate standalone documentation files (see ADR-0004).

## AI-Assisted Contributions

If you use coding agents or automated assistants, follow the repository
governance rules and workflows documented in [AGENTS.md](AGENTS.md). You remain
responsible for understanding, reviewing, and verifying every line you submit.

## Review Expectations

JPEGView-nt is a small, maintainer-run project, so reviews may take time.
Please respond to feedback constructively, keep mandatory CI checks green, and
update relevant docs (`README.md`, `docs/specs/`, or `CHANGELOG.txt` where
appropriate) in the same PR as user-visible behavior changes.

## Licensing

JPEGView-nt is licensed under the **GNU General Public License v2.0 or later**
(see [LICENSE](LICENSE) and [COPYING.txt](COPYING.txt)). By submitting a
contribution to this repository, you agree that your contribution is licensed
under GPL-2.0-or-later without additional terms, and you confirm that you have
the right to submit the code or assets. Bundled third-party components retain
their respective licenses as documented in
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
