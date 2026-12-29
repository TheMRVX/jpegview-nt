# Archive: Wave 1 & Wave 2 Stabilization and Upstream Ports

- **Archived:** 2026-12-29
- **Status:** Completed & merged to `master` (HEAD `946a560`)
- **Specs:** [PRODUCT-SPEC.md](../../specs/PRODUCT-SPEC.md), [TECHNICAL-SPEC.md](../../specs/TECHNICAL-SPEC.md)
- **Key ADRs:** [ADR-0002](../../decisions/0002-x64-avx2-500m-pixel-cap-and-bundled-library-constraints.md), [ADR-0003](../../decisions/0003-windows-codeql-advanced-setup-and-ci-modernization.md), [ADR-0004](../../decisions/0004-english-only-documentation.md)

## Merged Pull Requests

| PR | Commit | Scope | Issues |
| --- | --- | --- | --- |
| `#1` | `4e6ac28` | Promote English to primary language, sync `CHANGELOG.txt`, update fork branding | — |
| `#2` | `5b9b66f` | Add CodeQL workflow and Dependabot config | — |
| `#26` | `9dc6ca1` | Remove retired `windows-2019` workflows and modernize `Release\|x64` build (`T-01`) | — |
| `#27` | `a0ca264` | Port Wave 1 upstream improvements from `sylikc/jpegview` (`T-02`) | `#3` (partial), `#4`, `#11` (partial), `#14`, `#15` (partial) |
| `#28` | `af9f21d` | Adopt `TheMRVX/sdd-template` (SDD & Docs-as-Code) | — |
| `#29` | `de29d95` | Resolve all 16 CodeQL C++ security and UB alerts | — |
| `#30` | `feb8c90` | Complete Wave 1: EXIF IFD0/mirror, long-path audit, `zh-tw` l10n (`T-03`, `T-04`, `D-01`) | `#3`, `#11`, `#15` |
| `#31` | `019d42a` | Single-pass deduplicated scan, async `FileList` seeding, `LoopSubFolders` fixes (`T-05`) | `#5`, `#10` |
| `#32` | `9f20b06` | Rewrite `README.md`, add third-party license notices, drop non-English docs (ADR-0004) | — |
| `#33` | `ebf4c42` | Shutdown stability, alpha/DPI preservation, wallpaper path/style, INI/window state (`T-06a`) | `#6`, `#7`, `#8`, `#9` |
| `#34` | `b16353d` | ICC color management, APNG concurrency, and rendering flicker fixes (`T-06b`) | `#12`, `#13` |
| `#35` | `8794164` | Preserve source JPEG quality and chroma subsampling on save (`T-07`) | `#16` |
| `#36` | `5eb961c` | Self-contained DDS image format support (`DDSWrapper` + CC0 `BcnDecode`) (`T-07`) | `#17` |
| `#37` | `285d323` | Headless `/converttojpeg` CLI conversion mode (`T-07`) | `#19` |
| `#38` | `a06d395` | Windows 10/11 dark mode, Mica backdrop, and transparent title bar (`T-07`) | `#20` |
| `#39` | `d63d8f0` | Manual `windows-2022` workflow to build `libjxl 0.12.0` + `brotli 1.2.1` x64 encoder binaries | `#18` (prep) |
| `#40` | `01ad1c4` | Disambiguate `brotli v1.2.1` tag check in `build-libjxl-x64.yml` | `#18` (prep) |
| `#41` | `946a560` | JXL write (lossy/lossless + straight alpha) and lossless JPEG-to-JXL transcode (`T-07`) | `#18` |

## Wave 1 — Quick Wins & Safe Upstream Ports

- [x] **T-01: Modernize CI build workflows onto `windows-2022`** (PR `#26`, merged)
  - **Priority:** Must
  - **Files:** `.github/workflows/build-release-x64.yml`, retired `windows-2019` workflows & actions
  - **Scope:** Remove stuck `windows-2019` / Win32 / WiX workflows and modernize `Release|x64` CI build.
  - **Verify:** GitHub Actions `Build Release|x64`, `CodeQL`, and `Gitleaks` checks passed.

- [x] **T-02: Port Wave 1 upstream improvements** (PR `#27`, merged — Issues `#3` partial, `#4`, `#11` partial, `#14`, `#15` partial)
  - **Priority:** Must
  - **Files:** `src/JPEGView/EXIFReader.cpp`, `src/JPEGView/JXLWrapper.cpp`, `src/JPEGView/ImageLoadThread.cpp`, `src/WICLoader/WICLoader.cpp`, `src/WICLoader/MaxImageDef.h`, `src/JPEGView/LongPathAware.manifest`, `src/JPEGView/JPEGView.vcxproj`, `src/JPEGView/ImageProcessingTypes.h`, `src/JPEGView/Helpers.cpp`, `src/JPEGView/FileList.cpp`, `src/JPEGView/Config/language/strings_nl.txt`
  - **Scope:** EXIF bounds + GPS-only fix, JXL/TIFF `size_t` & WIC fallback (keeping 500M px cap per ADR-0002), `LongPathAware` manifest, ICO/WMF/EMF + `.hif` detection, Dutch (`nl`) translation.
  - **Verify:** GitHub Actions `CodeQL (c-cpp)` MSBuild succeeded, XML valid, INI parity clean.

- [x] **T-03: Complete remaining Issue `#3` EXIF fixes** (PR `#30`, merged — closes `#3`)
  - **Priority:** Should
  - **Files:** `src/JPEGView/EXIFReader.h`, `src/JPEGView/EXIFReader.cpp`, `src/JPEGView/JPEGImage.h`, `src/JPEGView/JPEGImage.cpp`
  - **Scope:** Add IFD0 shooting metadata fallback (`sylikc/jpegview#393`), bounds-check APP1 string/rational readers, and support mirrored EXIF orientation tags 2, 4, 5, 7 (`#314`).
  - **Verify:** `Build Release|x64` and `CodeQL (c-cpp)` green.

- [x] **T-04: Refresh Traditional Chinese translation & audit `MAX_PATH` buffers** (PR `#30`, merged — closes `#11`, `#15`)
  - **Priority:** Could
  - **Files:** `src/JPEGView/Config/language/strings_zh-tw.txt`, `src/JPEGView/Helpers.h`, `src/JPEGView/Helpers.cpp`, `src/JPEGView/FileList.cpp`, `src/JPEGView/EXIFHelpers.cpp`, `src/JPEGView/DirectoryWatcher.cpp`, `src/JPEGView/BatchCopyDlg.cpp`, `src/JPEGView/UserCommand.cpp`, `src/JPEGView/FileOpenDialog.h`, `src/JPEGView/FileOpenDialog.cpp`, `src/JPEGView/MainDlg.cpp`, `src/JPEGView/CropCtl.cpp`
  - **Scope:** Update Taiwan Traditional Chinese wording (`sylikc/jpegview#338`), fix `CFileList::DeleteFile` stack buffer overflow, replace WTL `CFindFile` with `Helpers::CLongFindFile`, add `Helpers::GetFullPathNameLong` / dynamic `GetShortFilePath` / `DragQueryFile`, and use 32,768-TCHAR Open/Save/Crop dialogs.
  - **Verify:** UTF-8 no-BOM / 429-key / format-specifier check on `strings_zh-tw.txt`; `Build Release|x64` and `CodeQL (c-cpp)` green.

## Wave 2 — Performance, Bugs & Selective Upstream Ports

- [x] **T-05: Single-pass `FindFiles`, deduplicated extension set, async `FileList`, and `LoopSubFolders` fixes** (PR `#31`, merged — closes `#5`, `#10`)
  - **Priority:** Must
  - **Files:** `src/JPEGView/FileList.h`, `src/JPEGView/FileList.cpp`, `src/JPEGView/JPEGProvider.cpp`, `src/JPEGView/MainDlg.h`, `src/JPEGView/MainDlg.cpp`, `src/JPEGView/MessageDef.h`, `src/JPEGView/SettingsProvider.h`, `src/JPEGView/SettingsProvider.cpp`
  - **Scope:** Single-pass `CLongFindFile` enumeration with deduplicated `std::unordered_set` extension lookup (`#181`), per-thread RNG, async worker seeding with `WM_FILELIST_SCAN_COMPLETED` (`#408`), natural-sort cycle-safe `NM_LoopSubDirectories` traversal (`#10`), empty-root auto-descent, `WrapAroundFolder()` across navigation modes, and INI key whitespace/filename fixes.
  - **Verify:** `Build x64 (Release)`, `CodeQL`, `Gitleaks`, and `Docs CI` green.

- [x] **T-06a: Fix shutdown crashes, alpha/DPI preservation, wallpaper handling, and INI/window state** (PR `#33`, merged — closes `#6`, `#7`, `#8`, `#9`)
  - **Priority:** Should
  - **Files:** `WorkThread.*`, `ImageLoadThread.*`, `JPEGProvider.cpp`, `ProcessingThreadPool.*`, `DirectoryWatcher.*`, `JPEGView.cpp`, `Helpers.cpp`, `TJPEGWrapper.*`, `JPEGImage.*`, `WEBPWrapper.*`, `QOIWrapper.*`, `SaveImage.cpp`, `DesktopWallpaper.cpp`, `SettingsProvider.*`, `MainDlg.*`, `JPEGView.rc`, `Config/JPEGView.ini`, `Config/JPEGView.ini.tpl`
  - **Scope:** Eliminate exit crash/UAF/thread-pool races (`#6`), preserve non-opaque alpha on crop/save and JPEG DPI/EXIF (`#7`), fix double-backslash wallpaper path and preserve Windows `WallpaperStyle` (`#8`), and fix `OverwriteOriginalFileWithoutSaveDialog`, minimal user INI stub, `StickyWindowMaximized=false`, fullscreen maximize restore, and GIF `KeepParameters` (`#9`).
  - **Verify:** `Build Release|x64`, `CodeQL`, `Gitleaks`, `Docs CI`, and INI parity check green.

- [x] **T-06b: Fix ICC color management, APNG concurrency, and zoom/open flicker** (PR `#34`, merged — closes `#12`, `#13`)
  - **Priority:** Should
  - **Files:** `ICCProfileTransform.*`, `JXLWrapper.*`, `PNGWrapper.*`, `WEBPWrapper.*`, `AVIFWrapper.*`, `TJPEGWrapper.cpp`, `RAWWrapper.cpp`, `ImageLoadThread.*`, `JPEGProvider.cpp`, `PaintMemDCMgr.*`, `PanelMgr.cpp`, `ZoomNavigator*.*`, `CropCtl.*`, `MainDlg.*`
  - **Scope:** Auto monitor ICC via `GetICMProfileW`, `lcms2` routing for JPEG/PNG/JXL 16-bit XYB/WebP/AVIF/RAW (`#12`), thread-safe file-keyed animated caches with RAII locks and APNG `fcTL`/hidden-first-frame/`setjmp` fixes keeping ADR-0002 library pins (`libpng-apng 1.6.40`, `zlib 1.3`, 500M px cap), and double-buffered `OnPaint` / synchronous `AdjustWindowToImage` / dark background open (`#13`).
  - **Verify:** `AC-12-01`–`AC-12-03`, `AC-13-01`–`AC-13-03`; `Build Release|x64`, `CodeQL`, `Gitleaks`, and `Docs CI` green (0 open CodeQL alerts).

  | AC-ID | Priority | Condition | Requirement | Verification |
  | --- | --- | --- | --- | --- |
  | `AC-12-01` | P0 | Happy | JPEG (`tj3GetICCProfile`) and PNG (`png_get_iCCP`) route through `lcms2` to monitor ICC (`GetICMProfileW`) or sRGB fallback when `UseEmbeddedColorProfiles=true` and `ForceGDIPlus=false`. | `Build Release\|x64`, `CodeQL` |
  | `AC-12-02` | P0 | Happy | JXL decodes `JXL_TYPE_UINT16` (`FORMAT_RGBA_16 -> TYPE_BGRA_8`) with `JxlDecoderSetUnpremultiplyAlpha(JXL_TRUE)` when ICC enabled, and prefers sRGB encoding when disabled. | `Build Release\|x64`, `CodeQL` |
  | `AC-12-03` | P0 | Boundary / Negative | Missing/corrupt ICC or mismatched color space never fails load; `cmsSigGrayData` transforms row-by-row preserving alpha; `CreateLabTransform` works regardless of INI flag; 64-bit `size_t` strides; mutex-protected `lcms2` caches; `RAWWrapper` guards `colors == 3`. | `Build Release\|x64`, `CodeQL` |
  | `AC-13-01` | P0 | Happy | APNG (pinned `libpng-apng 1.6.40` / `zlib 1.3`), animated WebP, JXL, and AVIF use RAII locks, file-keyed caches, no cross-format cache wipes, and disable backward read-ahead during animation. | `Build Release\|x64`, `CodeQL` |
  | `AC-13-02` | P0 | Boundary / Negative | `PNGWrapper` zero-initializes buffers (`calloc`), validates `fcTL` bounds, skips hidden `IDAT` without off-by-one, seeks `targetFrameIndex`, keeps `setjmp` frames pure POD; `AVIFWrapper` enforces dimension/500M-px caps. | `Build Release\|x64`, `CodeQL` |
  | `AC-13-03` | P0 | Happy / Boundary | Double-buffered `OnPaint`, synchronous `AdjustWindowToImage`, `m_backBrush` on `WM_CTLCOLORDLG`/pre-first-paint/`m_bLockPaint`, hidden fullscreen until positioned, guarded `UpdateWindow()`. | `Build Release\|x64`, `CodeQL` |

- [x] **T-07: Selectively port Wave 2 features** (PRs `#35`–`#41`, merged — closes `#16`, `#17`, `#18`, `#19`, `#20`)
  - **Priority:** Could
  - **Files:** `TJPEGWrapper`/`SaveImage` (`#16`), `DDSWrapper`/`BcnDecode` (`#17`), `JXLWrapper` write API + rebuilt `libjxl 0.12.0`/`brotli 1.2.1` x64 DLLs (`#18`), `JPEGView.cpp` `/converttojpeg` (`#19`), `TitleBarPanel`/`WindowsTheme` (`#20`)
  - **Scope:**
    - [x] `#16`: Preserve source JPEG quality (zigzag-aware DQT estimation) and chroma subsampling on save (`JPEGSaveQuality=0` default) (PR `#35`, merged).
    - [x] `#17`: Add self-contained DirectDraw Surface (`.dds`) decoding via `DDSWrapper` + hardened public-domain (CC0) `BcnDecode` (PR `#36`, merged).
    - [x] `#18`: Rebuild full `libjxl 0.12.0` + `brotli 1.2.1` x64 encoder/decoder DLLs via `build-libjxl-x64.yml` (PR `#39`/`#40`, run `52484888103`) and port hardened JXL write (lossy/lossless + straight alpha) and lossless JPEG-to-JXL transcode (PR `#41`, merged).
    - [x] `#19`: Add headless `/converttojpeg` CLI mode for HEIC/HEIF/HIF, WebP, and other non-JPEG formats with portable sRGB output, EXIF orientation normalization, overwrite protection, and `/quiet` flag (PR `#37`, merged).
    - [x] `#20`: Add Windows 10/11 dark mode, Windows 11 non-client Mica backdrop (`WindowsTheme.*`), and toggleable transparent title bar (`TitleBarPanel*`) (PR `#38`, merged).
  - **Verify:** `AC-17-01`–`AC-17-04`, `AC-18-01`–`AC-18-04`, `AC-19-01`–`AC-19-04`, `AC-20-01`–`AC-20-04`; `Build Release|x64`, `CodeQL (c-cpp)`, `Gitleaks`, and `Docs CI` green (0 open CodeQL alerts). Release artifact for PR `#41` verified to contain all 6 JXL/brotli DLLs (`jxl.dll`, `jxl_cms.dll`, `jxl_threads.dll`, `brotlicommon.dll`, `brotlidec.dll`, `brotlienc.dll`) and no `jxl_dec.dll`.

  | AC-ID | Priority | Condition | Requirement | Verification |
  | --- | --- | --- | --- | --- |
  | `AC-17-01` | P0 | Happy | `DDSWrapper` decodes uncompressed RGB/RGBA/luminance/alpha/palette8, FourCC (`DXT1`–`DXT5`, `ATI1`/`ATI2`, `BC4U`/`BC4S`, `BC5U`/`BC5S`), and DX10 (`BC1`–`BC7`, `R8G8B8A8`, `B8G8R8A8`, `B8G8R8X8`, `R8`) surfaces to 32bpp straight-alpha BGRA with zero external DLLs. | ASan/UBSan BCn harness, `Build Release\|x64`, `CodeQL` |
  | `AC-17-02` | P0 | Boundary | Non-multiple-of-4 BC1–BC7 dimensions (`1x1`, `3x5`, `5x3`, `7x9`) clip per pixel with `size_t` indexing; `BC4`/`BC5`/`BC6H` emit opaque alpha (`255`); `DXT2`/`DXT4` unpremultiply alpha before `ExtractAlphaChannel`. | ASan/UBSan BCn harness, `Build Release\|x64`, `CodeQL` |
  | `AC-17-03` | P0 | Negative | Malformed headers (`dwSize != 124`, `pixelFormat.dwSize != 32`), zero/oversized dimensions (`> 65535` or `> 500M` px per ADR-0002), truncated files (checked against `remainingBytes` before allocation), invalid BC6H mode `0x1F`, NaN/Inf half-floats, and `mask == 0` / high-bit masks never crash, overflow, or invoke UB. | ASan/UBSan BCn harness, `Build Release\|x64`, `CodeQL` |
  | `AC-17-04` | P1 | Integration | `.dds` is detected by magic bytes (`"DDS "`) and extension (`Helpers::GetImageFormat`, `FileList`, `FileExtensionsDlg`), uses `new(std::nothrow)[]`/`delete[]` ownership matching `~CJPEGImage()`, and preserves straight alpha on `CImageLoadThread`. | `Build Release\|x64`, `CodeQL`, `Docs CI` |
  | `AC-18-01` | P0 | Happy | Rebuilt `libjxl 0.12.0` + `brotli 1.2.1` x64 `jxl.dll`/`jxl_cms.dll`/`brotlienc.dll`/`jxl.lib` (no downgrade per ADR-0002) link cleanly in `Release\|x64` with `jxl.dll` delay-loaded and all 6 DLLs copied to output. | `build-libjxl-x64.yml` run `52484888103`, `Build Release\|x64`, `CodeQL` |
  | `AC-18-02` | P0 | Happy | `JxlReader::Compress` and `SaveJXL` encode 24-bit BGR and 32-bit straight-BGRA images to lossy (`JXLSaveQuality=85`, distance clamped `>= 0.1f`) or lossless (`uses_original_profile=JXL_TRUE`, `JxlEncoderSetFrameLossless`) sRGB JXL with alpha preservation. | `Build Release\|x64`, `CodeQL` |
  | `AC-18-03` | P0 | Happy / Boundary | `IDM_CONVERT_JXL` / `CSaveImage::ConvertToJXL` / `JxlReader::CompressJPEG` losslessly transcode source JPEG (`CurrentFileName(false)`) with `JxlEncoderStoreJPEGMetadata(JXL_TRUE)` without truncating or overwriting the source file, respecting `MAX_JPEG_FILE_SIZE` and 500M px / 65535 dimension caps. | `Build Release\|x64`, `CodeQL` |
  | `AC-18-04` | P1 | Integration | `JXLSaveQuality=85` and `DefaultSaveFormat` comment maintain exact `JPEGView.ini`/`JPEGView.ini.tpl` parity; `IDM_CONVERT_JXL` registered in `resource.h`, `JPEGView.rc`, and `symbols.km`; `bCanSaveDirectly` supports `IF_JXL`. | INI parity check, `Docs CI` |
  | `AC-19-01` | P0 | Happy | `/converttojpeg` converts HEIC/HEIF/HIF, WebP, and other non-JPEG inputs to JPEG beside the source without creating a viewer window or forwarding to an existing single instance. | `Build Release\|x64`, `CodeQL` |
  | `AC-19-02` | P0 | Happy | Output JPEGs target portable standard sRGB (`ICCProfileTransform::ForceSRGBOutput(true)`), preserve EXIF metadata with upright orientation (`1`), and respect `JPEGSaveQuality`. | `Build Release\|x64`, `CodeQL` |
  | `AC-19-03` | P0 | Boundary / Negative | Existing target files never overwrite (numbered suffix bounded to `10000`); dot-in-directory paths stay intact; `/ini` values and switches are skipped; directories, JPEGs, and empty args fail cleanly with exit code `1`; `/quiet`/`/silent` suppresses error dialogs. | `Build Release\|x64`, `CodeQL` |
  | `AC-19-04` | P1 | Lifecycle | `CJPEGProvider` clears completed/failed requests after each item and joins all workers before `CProcessingThreadPool::StopAllThreads()` and `GdiplusShutdown()`. | `Build Release\|x64`, `CodeQL`, `Docs CI` |
  | `AC-20-01` | P0 | Happy | `WindowsTheme` dynamically loads `uxtheme.dll` and `dwmapi.dll` with `LOAD_LIBRARY_SEARCH_SYSTEM32` (no new link libs, `_WIN32_WINNT 0x0501` clean) to apply dark title bar/menus (`WindowTheme=auto\|dark\|light`) and Windows 11 non-client backdrop (`WindowBackdrop=mica\|micaalt\|acrylic\|none`) without touching GDI client area. | `Build Release\|x64`, `CodeQL` |
  | `AC-20-02` | P0 | Happy | `CTitleBarPanel`/`CTitleBarPanelCtl` provide toggleable transparent title bar (`IDM_TRANSPARENT_TITLE_BAR`, `Ctrl+Shift+F11`, `TransparentTitleBarOnStartup=false`) with `WM_NCCALCSIZE` frame removal (keeping maximized monitor inset) and resize/drag `WM_NCHITTEST`. | `Build Release\|x64`, `CodeQL` |
  | `AC-20-03` | P0 | Boundary | `IDM_HIDE_TITLE_BAR` and `IDM_TRANSPARENT_TITLE_BAR` remain mutually exclusive in menu state and transitions; `WM_SETTINGCHANGE` (`ImmersiveColorSet`) and exiting fullscreen refresh DWM theme/backdrop; pre-Win10/Win11 OS builds degrade gracefully. | `Build Release\|x64`, `CodeQL` |
  | `AC-20-04` | P1 | Integration | `JPEGView.ini` and `JPEGView.ini.tpl` maintain exact key/value parity; legacy VS2017/`JPEGView_ru.ini`/old workflows remain excluded. | INI parity check, `Docs CI` |

## Documentation Tasks Completed

- [x] **D-01:** Updated `docs/specs/TECHNICAL-SPEC.md`, `docs/plans/PLAN.md`, and `CHANGELOG.txt` to reflect merged PRs `#26`, `#27`, `#29`, and Wave 1 completion (`#3`, `#11`, `#15`).
- [x] **D-02:** Archived completed Wave 1 & Wave 2 plans into this document.
