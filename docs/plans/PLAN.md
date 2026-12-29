# Plan: Upstream Stabilization & Integration Roadmap

- **Specs:** [PRODUCT-SPEC.md](../specs/PRODUCT-SPEC.md), [TECHNICAL-SPEC.md](../specs/TECHNICAL-SPEC.md)
- **Branch / Worktree:** `feat/filelist-perf-and-loop-subfolders` (Wave 2 PR 1 ready; PR 2 `#6`–`#9` and PR 3 `#12`–`#13` next)

## Wave 1 — Quick Wins & Safe Upstream Ports

- [x] **T-01: Modernize CI build workflows onto `windows-2022`** (PR `#26`, merged)
  - **Priority:** Must
  - **Files:** `.github/workflows/build-release-x64.yml`, retired `windows-2019` workflows & actions
  - **Scope:** Remove stuck `windows-2019` / Win32 / WiX workflows and modernize `Release|x64` CI build.
  - **Verify:** GitHub Actions `Build Release|x64`, `CodeQL`, and `Gitleaks` checks pass.

- [x] **T-02: Port Wave 1 upstream improvements** (PR `#27`, merged — Issues `#3` partial, `#4`, `#11` partial, `#14`, `#15` partial)
  - **Priority:** Must
  - **Files:** `src/JPEGView/EXIFReader.cpp`, `src/JPEGView/JXLWrapper.cpp`, `src/JPEGView/ImageLoadThread.cpp`, `src/WICLoader/WICLoader.cpp`, `src/WICLoader/MaxImageDef.h`, `src/JPEGView/LongPathAware.manifest`, `src/JPEGView/JPEGView.vcxproj`, `src/JPEGView/ImageProcessingTypes.h`, `src/JPEGView/Helpers.cpp`, `src/JPEGView/FileList.cpp`, `src/JPEGView/Config/language/strings_nl.txt`
  - **Scope:** EXIF bounds + GPS-only fix, JXL/TIFF `size_t` & WIC fallback (keeping 500M px cap per ADR-0002), `LongPathAware` manifest, ICO/WMF/EMF + `.hif` detection, Dutch (`nl`) translation.
  - **Verify:** GitHub Actions `CodeQL (c-cpp)` MSBuild succeeds, XML valid, INI parity clean.

- [x] **T-03: Complete remaining Issue `#3` EXIF fixes** (`feat/complete-wave-1`)
  - **Priority:** Should
  - **Files:** `src/JPEGView/EXIFReader.h`, `src/JPEGView/EXIFReader.cpp`, `src/JPEGView/JPEGImage.h`, `src/JPEGView/JPEGImage.cpp`
  - **Scope:** Add IFD0 shooting metadata fallback (`sylikc/jpegview#393`), bounds-check APP1 string/rational readers, and support mirrored EXIF orientation tags 2, 4, 5, 7 (`#314`).
  - **Verify:** `AC-ID` table approved first (per `.agents/rules/critical-modules.md`); `Build Release|x64` and `CodeQL (c-cpp)` green.

- [x] **T-04: Refresh Traditional Chinese translation & audit `MAX_PATH` buffers** (`feat/complete-wave-1` — closes `#11`, `#15`)
  - **Priority:** Could
  - **Files:** `src/JPEGView/Config/language/strings_zh-tw.txt`, `src/JPEGView/Helpers.h`, `src/JPEGView/Helpers.cpp`, `src/JPEGView/FileList.cpp`, `src/JPEGView/EXIFHelpers.cpp`, `src/JPEGView/DirectoryWatcher.cpp`, `src/JPEGView/BatchCopyDlg.cpp`, `src/JPEGView/UserCommand.cpp`, `src/JPEGView/FileOpenDialog.h`, `src/JPEGView/FileOpenDialog.cpp`, `src/JPEGView/MainDlg.cpp`, `src/JPEGView/CropCtl.cpp`
  - **Scope:** Update Taiwan Traditional Chinese wording (`sylikc/jpegview#338`), fix `CFileList::DeleteFile` stack buffer overflow, replace WTL `CFindFile` with `Helpers::CLongFindFile`, add `Helpers::GetFullPathNameLong` / dynamic `GetShortFilePath` / `DragQueryFile`, and use 32,768-TCHAR Open/Save/Crop dialogs.
  - **Verify:** UTF-8 no-BOM / 429-key / format-specifier check on `strings_zh-tw.txt`; `Build Release|x64` and `CodeQL (c-cpp)` green.

## Wave 2 — Performance, Bugs & Selective Upstream Ports

- [x] **T-05: Single-pass `FindFiles`, deduplicated extension set, async `FileList`, and `LoopSubFolders` fixes** (`feat/filelist-perf-and-loop-subfolders` — closes `#5`, `#10`)
  - **Priority:** Must
  - **Files:** `src/JPEGView/FileList.h`, `src/JPEGView/FileList.cpp`, `src/JPEGView/JPEGProvider.cpp`, `src/JPEGView/MainDlg.h`, `src/JPEGView/MainDlg.cpp`, `src/JPEGView/MessageDef.h`, `src/JPEGView/SettingsProvider.h`, `src/JPEGView/SettingsProvider.cpp`
  - **Scope:** Single-pass `CLongFindFile` enumeration with deduplicated `std::unordered_set` extension lookup (`#181`), per-thread RNG, async worker seeding with `WM_FILELIST_SCAN_COMPLETED` (`#408`), natural-sort cycle-safe `NM_LoopSubDirectories` traversal (`#10`), empty-root auto-descent, `WrapAroundFolder()` across navigation modes, and INI key whitespace/filename fixes.
  - **Verify:** `Build x64 (Release)`, `CodeQL`, `Gitleaks`, and `Docs CI` green; large-folder and subfolder-loop smoke test on Windows.

- [ ] **T-06: Triage and fix remaining P1 stability & fidelity bugs** (Issues `#6`–`#9` in PR 2, `#12`–`#13` in PR 3)
  - **Priority:** Should
  - **Files:** Respective modules per issue (`WorkThread`, `ImageLoadThread`, `JPEGProvider`, `SaveImage`, `DesktopWallpaper`, `SettingsProvider`, `ICCProfileTransform`, `JXLWrapper`, `PNGWrapper`, `TJPEGWrapper`, `MainDlg`)
  - **Scope:** Two focused sequential PRs (`PR 2: #6–#9`, `PR 3: #12–#13`) while preserving ADR-0002 library pins (`libpng-apng 1.6.40`, `zlib 1.3`, 500M px cap).
  - **Verify:** `Build x64 (Release)`, `CodeQL`, `Gitleaks`, and `Docs CI` green; manual repro verification on Windows.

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

- [x] **D-01:** Update `docs/specs/TECHNICAL-SPEC.md`, `docs/plans/PLAN.md`, and `CHANGELOG.txt` to reflect merged PRs `#26`, `#27`, `#29`, and Wave 1 completion (`#3`, `#11`, `#15`). (`README.md` / `README.ja.md` already reflect 29 languages and ICO/WMF/EMF/HIF.)
- [ ] **D-02:** Archive completed wave plans to `docs/archive/tracking/YYYY-MM-DD-<slug>.md` during `/ship` (Phase 6).
