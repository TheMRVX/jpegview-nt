# Plan: Upstream Stabilization & Integration Roadmap

- **Specs:** [PRODUCT-SPEC.md](../specs/PRODUCT-SPEC.md), [TECHNICAL-SPEC.md](../specs/TECHNICAL-SPEC.md)
- **Branch / Worktree:** `docs/adopt-sdd-template` (active tracking; implement each task in its own feature branch)

## Wave 1 — Quick Wins & Safe Upstream Ports

- [x] **T-01: Modernize CI build workflows onto `windows-2022`** (PR `#26`, awaiting merge)
  - **Priority:** Must
  - **Files:** `.github/workflows/build-release-x64.yml`, retired `windows-2019` workflows & actions
  - **Scope:** Remove stuck `windows-2019` / Win32 / WiX workflows and modernize `Release|x64` CI build.
  - **Verify:** GitHub Actions `Build Release|x64`, `CodeQL`, and `Gitleaks` checks pass.

- [x] **T-02: Port Wave 1 upstream improvements** (PR `#27`, Issues `#3` partial, `#4`, `#11` partial, `#14`, `#15` partial — awaiting merge)
  - **Priority:** Must
  - **Files:** `src/JPEGView/EXIFReader.cpp`, `src/JPEGView/JXLWrapper.cpp`, `src/JPEGView/ImageLoadThread.cpp`, `src/WICLoader/WICLoader.cpp`, `src/WICLoader/MaxImageDef.h`, `src/JPEGView/LongPathAware.manifest`, `src/JPEGView/JPEGView.vcxproj`, `src/JPEGView/ImageProcessingTypes.h`, `src/JPEGView/Helpers.cpp`, `src/JPEGView/FileList.cpp`, `src/JPEGView/Config/language/strings_nl.txt`
  - **Scope:** EXIF bounds + GPS-only fix, JXL/TIFF `size_t` & WIC fallback (keeping 500M px cap per ADR-0002), `LongPathAware` manifest, ICO/WMF/EMF + `.hif` detection, Dutch (`nl`) translation.
  - **Verify:** GitHub Actions `CodeQL (c-cpp)` MSBuild succeeds, XML valid, INI parity clean.

- [ ] **T-03: Complete remaining Issue `#3` EXIF fixes**
  - **Priority:** Should
  - **Files:** `src/JPEGView/EXIFReader.cpp`, `src/JPEGView/EXIFDisplayCtl.cpp`
  - **Scope:** Add IFD0 shooting metadata fallback (`sylikc/jpegview#393`) and mirrored orientation support (`#314`).
  - **Verify:** `AC-ID` table approved first (per `.agents/rules/critical-modules.md`); `Build Release|x64` and `CodeQL (c-cpp)` green.

- [ ] **T-04: Refresh Traditional Chinese translation & audit `MAX_PATH` buffers** (remaining `#15`, `#11`)
  - **Priority:** Could
  - **Files:** `src/JPEGView/Config/language/strings_zh-tw.txt`, open/save path helpers
  - **Scope:** Update missing `zh-tw` keys (`sylikc/jpegview#338`) and audit fixed `MAX_PATH` buffers on critical open/save paths.
  - **Verify:** UTF-8 check on `strings_zh-tw.txt`; `Build Release|x64` green.

## Wave 2 — Performance, Bugs & Selective Upstream Ports

- [ ] **T-05: Single-pass `FindFiles`, deduplicated extension set, and async `FileList`** (Issue `#5`)
  - **Priority:** Must
  - **Files:** `src/JPEGView/FileList.cpp`, `src/JPEGView/FileList.h`, `src/JPEGView/JPEGProvider.cpp`
  - **Scope:** Selectively extract single-pass scanning and async seeding from `sylikc/jpegview#408` + deduplicated `std::unordered_set` (`#181`); skip already-merged 64-core / `unordered_map` / `HEIFWrapper` changes.
  - **Verify:** `Build Release|x64` and `CodeQL (c-cpp)` green; large-folder browsing smoke test on Windows.

- [ ] **T-06: Triage and fix P1 stability & fidelity bugs** (Issues `#6`–`#10`, `#12`, `#13`)
  - **Priority:** Should
  - **Files:** Respective modules per issue (`JPEGProvider`, `SaveImage`, `DesktopWallpaper`, `SettingsProvider`, `ICCProfileTransform`, `PNGWrapper`)
  - **Scope:** One focused PR per bug cluster; re-test `#12` against `lcms2 2.19.1` / `libjxl 0.12.0` before editing.
  - **Verify:** `Build Release|x64` and `CodeQL (c-cpp)` green; manual repro verification on Windows.

- [ ] **T-07: Selectively port Wave 2 features** (Issues `#16`–`#20`)
  - **Priority:** Could
  - **Files:** `TJPEGWrapper`/`SaveImage` (`#16`), `DDSWrapper`/`BcnDecode` (`#17`), `JXLWrapper` write API without downgrading DLLs (`#18`), `JPEGView.cpp` `/converttojpeg` (`#19`), `TitleBarPanel` (`#20`)
  - **Scope:** Run `/specify` and `/plan` before each feature PR; preserve ADR-0002 bundled library pins.
  - **Verify:** `Build Release|x64`, `CodeQL (c-cpp)`, and `Docs CI` green.

## Wave 3 — Backlog & Exploratory Roadmap

- [ ] **T-08: Evaluate Wave 3 UX pack and exploratory items** (Issues `#21`–`#25`)
  - **Priority:** Won't (this cycle)
  - **Files:** To be scoped via `/specify` when prioritized
  - **Scope:** UX pack (`#21`), ARM64 / non-AVX2 (`#22`), archives (`#23`), HDR (`#24`), niche formats (`#25`).
  - **Verify:** Individual spec + ADR approval prior to implementation.

## Documentation Tasks

- [ ] **D-01:** Update `README.md`, `README.ja.md`, `docs/specs/TECHNICAL-SPEC.md`, and `CHANGELOG.txt` after merging PR `#26` and PR `#27` (Upward Spec-Sync for developers and end users).
- [ ] **D-02:** Archive completed wave plans to `docs/archive/tracking/YYYY-MM-DD-<slug>.md` during `/ship` (Phase 6).
