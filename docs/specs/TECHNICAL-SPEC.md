---
title: "JPEGView-nt — Technical Specification"
status: approved
owner: "TheMRVX"
last_updated: 2026-12-29
related_specs:
  - docs/specs/PRODUCT-SPEC.md
---

# JPEGView-nt — Technical Specification

## 1. Overview and Context

This specification translates [Product Specification](PRODUCT-SPEC.md) into the concrete Windows C++17 engineering design of `TheMRVX/jpegview-nt`.

- **Lineage:** `TheMRVX/jpegview-nt` → forked from `aviscaerulea/jpegview-nt` → forked from `sylikc/jpegview` (`v1.3.46.0` / `master`, commit `efd55a1`).
- **Toolchain:** Visual Studio 2022 (`v143` toolset pinned in `.vcxproj`) or VS 2026 (`/p:PlatformToolset=v145`), C++17, `/MT` static CRT for `JPEGView.exe`, `/MD` dynamic CRT for prebuilt codec DLLs, SSE2 baseline in `Release|x64` with per-file `/arch:AVX2` on `ApplyFilterAVX.cpp` and runtime CPUID dispatch (ADR-0005).
- **CI/CD:** GitHub Actions on `windows-2022` (`Build x64 (Release)`, `Release`, `CodeQL c-cpp`) and `ubuntu-latest` (`CodeQL python/actions`, `Gitleaks`, `Docs CI`).

## 2. Goals and Non-Goals

- **Technical Goals:** Maintain zero-regression `Release|x64` compilation via `src/JPEGView.sln`, deterministic third-party library security pins, thread-safe asynchronous decoding, and clean separation between living docs and ephemeral task plans.
- **Technical Non-Goals:** Maintaining legacy VS 2017/Win32 project builds, rewriting the WTL UI framework, or introducing automated submodule bumps via Dependabot for prebuilt Windows DLLs.

## 3. Architecture and C4 Diagrams

See [System Architecture](../architecture/SYSTEM-ARCHITECTURE.md) for Mermaid `C4Context`, `C4Container`, and image-loading pipeline diagrams.

### Format Wrappers and Fallback Chains

| Wrapper | Library | Formats | Delay-Load |
| --- | --- | --- | --- |
| `TJPEGWrapper` | `libjpeg-turbo` | JPEG (`jpg`, `jpeg`, `jfif`) | No (static) |
| `PNGWrapper` | `libpng-apng` | PNG, APNG | No (static) |
| `WEBPWrapper` | `libwebp` | WebP | No (static) |
| `JXLWrapper` | `libjxl` + `brotli` | JPEG XL | Yes |
| `HEIFWrapper` | `libheif` + `libde265` | HEIF/HEIC | Yes |
| `AVIFWrapper` | `libavif` + `dav1d` | AVIF | Yes |
| `RAWWrapper` | `LibRaw` | Camera RAW | Yes |
| `SvgReader` (`SVGWrapper`) | `lunasvg` + `zlib` | SVG, SVGZ | No (static) |
| `PsdReader` | Built-in | PSD, PSB | No |
| `DDSWrapper` (`BcnDecode`) | Built-in (CC0 `BcnDecode`) | DDS | No |
| `ReaderBMP` / `ReaderTGA` | Built-in | BMP, TGA | No |

Fallback order on decode failure:

- **HEIF:** `libheif` → WIC (`ProcessReadWICRequest`)
- **AVIF:** `libavif` → `libheif` → WIC
- **JPEG:** TurboJPEG → GDI+
- **BMP:** `CReaderBMP` → GDI+
- **Others:** GDI+

### Bundled Third-Party Library Versions

| Library | Upstream (`sylikc`) | Bundled Binary | Notes |
| --- | --- | --- | --- |
| `libjpeg-turbo` | 2.1.91 | **3.2.0** | Major upgrade, TurboJPEG leak fix |
| `libpng-apng` | 1.6.40 | **1.6.40** | Pinned; APNG playback regresses with 1.6.54/1.6.58 patches |
| `zlib` | 1.3 | **1.3** | Pinned with `libpng-apng`; 1.3.2 breaks `Z_SOLO` VS build |
| `libwebp` | 1.3.2 | **1.6.0** | AVX2/SSE2 optimizations; static lib rebuilt |
| `libjxl` | 0.9-snapshot | **0.12.0** | 4 CVE fixes, decode perf improvements; x64 rebuilt with encoder + `jxl_cms.dll` (`build-libjxl-x64.yml`) |
| `brotli` (in `libjxl`) | 1.0.9 | **1.2.1** | Fixes CVE-2026-111497 (must check out manually before rebuilding `libjxl`); includes `brotlienc.dll` |
| `libheif` | 1.19.8 | **1.23.7** | Multiple CVE/advisory fixes, faster `unci` loading |
| `libde265` | 1.0.16 | **1.1.3** | 8 CVE fixes, ~8% faster x86 decode, SPS/heap fixes |
| `libavif` | 1.3.0 | **1.4.2** | Robustness fixes, 16-bit AVIF support; x64 rebuilt with `-DAVIF_CODEC_DAV1D=SYSTEM` (`build-libavif-x64.yml`) and PE-import verified against `dav1d.dll` |
| `dav1d` | 1.5.1 | **1.5.4** | Multithreaded scheduling improvements |
| `LibRaw` | 0.21.1 | **0.22.3** | DNG 1.7, 6 TALOS fixes, CVE-2026-88387 hardening |
| `lcms2` | 2.15 | **2.19.1** | Security fixes, CMake build support |
| `lunasvg` | — | **Static** | SVG rendering (`plutovg` + `zlib`) |
| `mimalloc` | — | **Static** | `src/JPEGView/mimalloc/lib64/mimalloc.lib` (`/MT`, `MI_OVERRIDE=ON`, `/INCLUDE:mi_version`) |

## 4. Data Model and Interface Contracts

- **Configuration Contract:** `src/JPEGView/Config/JPEGView.ini` (global defaults, English comments) and `src/JPEGView/Config/JPEGView.ini.tpl` (user template, omits `StoreToEXEPath`). Every key/value edit must preserve parity unless intentionally changed by spec.
- **Localization Contract:** `src/JPEGView/Config/language/strings_*.txt` (29 languages, UTF-8 without BOM, tab-separated `key\tvalue`, loaded by `CNLS`; includes Dutch `nl` and revised Taiwan Traditional Chinese `zh-tw`).
- **WICLoader ABI:** Delay-loaded DLL (`src/WICLoader/WICLoader.cpp`) exporting `WICPresent()` and `LoadImageWithWIC(...)` using caller-supplied allocator/deallocator callbacks to decouple CRT heaps.
- **Key Defaults (Fork Policy):** `StoreToEXEPath=true`, `SkipFileOpenDialogOnStartup=true`, `NavigateWithMouseWheel=true`, `IniEditor=system`, `ShowFullScreen=false`, `DefaultWindowRect=auto`, `StickyWindowMaximized=false`, `FileDisplayOrder=FileName`, `AutoZoomModeFullscreen=FitNoZoom`, `WrapAroundFolder=false`, `ReadAheadBuffers=5`, `CPUCoresUsed=0`, `JPEGSaveQuality=0`, `JXLSaveQuality=85`, `TransparentTitleBarOnStartup=false`, `WindowTheme=auto`, `WindowBackdrop=mica`.

## 5. Capacity and Performance

JPEGView-nt combines 6 optimization layers on top of `mimalloc`:

1. **SIMD (`BasicProcessing.cpp`, `ApplyFilterAVX.cpp`):** SSE2 (8 px) / AVX2 (16 px) convolution filters, 14-bit fixed-point math, 32×32 block rotation, combined Y-direction filtering (`SampleDown_HQ_SIMD`).
2. **Multithreading (`ProcessingThreadPool.cpp`, `AVIFWrapper.cpp`, `HEIFWrapper.cpp`):** Horizontal strip splitting aligned to 16 px (AVX2) / 8 px (SSE), logical cores via `GetLogicalProcessorInformation` up to 64 (`CPUCoresUsed`), single-threaded below 100k px or height ≤ 12, parallel alpha blending (`AlphaBlendBackgroundParallel`, up to 8 threads).
3. **Bidirectional Read-Ahead (`JPEGProvider.cpp`):** `ReadAheadBuffers` (2–8, default 5) split 75% forward / 25% backward (`TOGGLE` and active animations disable backward prefetch so reverse frame `N-1` cannot race sequential decoders).
4. **Async Decoding (`ImageLoadThread.cpp`):** Magic-byte format detection with `WM_IMAGE_LOAD_COMPLETED` notifications.
5. **LRU Cache (`JPEGProvider.cpp`):** Timestamp eviction reserving one slot for read-ahead plus `FreeAllPossibleMemory()` retry on OOM.
6. **On-Demand `GetDIB()` (`JPEGImage.cpp`):** Two-level cache (`m_pDIBPixels`, `m_pDIBPixelsLUTProcessed`) prioritizing cache hit → incremental pan (`ResampleWithPan`) → LUT-only reapply → full SIMD resample.

Pixel and file-size ceilings (`src/JPEGView/MaxImageDef.h`): `MAX_IMAGE_PIXELS = 1024 * 1024 * 500` on x64 (prevents 32-bit `stride * height` wraparound), `MAX_IMAGE_DIMENSION = 65535`, `MAX_SVG_FILE_SIZE = 50 MB` (x64) / `20 MB` (x86).

## 6. Cross-Cutting Concerns

- **Color Management (`ICCProfileTransform.*`):** Thread-safe LittleCMS 2 (`lcms2 2.19.1`) pipeline targeting the active display's ICC profile via `GetICMProfileW` (refreshed on startup and `WM_DISPLAYCHANGE`, falling back to standard sRGB). When `UseEmbeddedColorProfiles=true` and `ForceGDIPlus=false`, JPEG (`tj3GetICCProfile`), PNG (`png_get_iCCP`), JXL (`JXL_TYPE_UINT16` / `FORMAT_RGBA_16 -> TYPE_BGRA_8` with `JxlDecoderSetUnpremultiplyAlpha(JXL_TRUE)`), WebP, AVIF, HEIF, PSD, and 3-channel RAW route through `lcms2` with `cmsGetColorSpace` RGB/Gray validation and 64-bit `size_t` row strides. Missing/unreadable JXL ICC gracefully falls back to preferred sRGB encoding, and `CreateLabTransform` remains active for Lab PSDs even when `UseEmbeddedColorProfiles=false`.
- **Security:** SVG `<image>` tags are rewritten to `<_mage` prior to parsing to prevent UNC/SMB NTLM leaks and bundled `stb_image` exploits; `dcraw_mod.cpp` is excluded from `Debug|x64` and `Release|x64` builds (`#ifdef WINXP` guard on header); EXIF string/rational/UserComment/thumbnail readers enforce APP1 bounds checks; APNG `fcTL` sub-rects are bounds-checked against canvas dimensions and `BeginReading`/`ReadNextFrame` isolate `setjmp` frames from C++ destructors; PNG `new[]`/`delete[]` and `JXLWrapper` `size_t` bugs are fixed; `DDSWrapper`/`BcnDecode` validate header sizes, enforce the 500M px/65535 dimension caps and `remainingBytes` before allocation, clip non-multiple-of-4 BC1–BC7 blocks with `size_t` indexing, and guard bit/shift operations against UB; all initial CodeQL C++ alerts are resolved; `brotli` is pinned at `v1.2.1`.
- **Static Analysis & Supply Chain:** CodeQL Advanced Setup builds `c-cpp` manually on `windows-2022` and scans `python` and `actions` on `ubuntu-latest`; `gitleaks` scans secrets; Dependabot updates `github-actions` weekly.
- **Metadata & Long-Path Compatibility:** `CEXIFReader` falls back to `IFD0` for shooting tags when `ExifIFD` is absent or lacks them, and `CJPEGImage` applies all 8 EXIF orientation values (including mirrored tags `2`, `4`, `5`, and `7` via one-time horizontal mirroring before `m_pLDC` construction). `Helpers::FindEXIFBlock` scans past non-Exif `APP1` blocks (e.g., XMP) with strict bounds checks; `CJPEGImage` tracks an optional straight alpha plane (allocated only for non-opaque images) synchronized across crop/rotate/mirror/resize and un-blended on full-size PNG/TIFF/WebP/JXL/QOI save, plus JPEG/GDI+ density metadata (retaining JFIF `APP0` ahead of `APP1` EXIF when units are DPI/DPCM). `TurboJpeg::EstimateQuality` extracts 8-bit luminance `DQT` table 0 in ITU-T T.81 zigzag order across multi-table segments so `JPEGSaveQuality=0` preserves source JPEG quality (fallback `85`) and chroma subsampling (`TJSAMP_444`/`422`/`420`/`440`). `LongPathAware.manifest` is paired with dynamic long-path helpers (`Helpers::CLongFindFile`, `Helpers::GetFullPathNameLong`, dynamic `GetShortFilePath` / `DragQueryFile`, overflow-safe `CFileList::DeleteFile`, and 32,768-TCHAR Open/Save/Crop dialogs).
- **Reliability & Rendering:** `ParameterDB` uses read-shared locking to prevent sharing violations on concurrent launches; `CWorkThread` and `CDirectoryWatcher` use `_beginthreadex` + explicit `CloseHandle`, atomic flags, auto-reset wakeups, and unconditional joins before tearing down caches; `CJPEGProvider` performs two-phase stop/join across all loader threads before releasing file-keyed global animated codec caches (`PNGWrapper`/`JXLWrapper`/`WEBPWrapper`/`AVIFWrapper`, all guarded with RAII critical sections while keeping `libpng-apng 1.6.40` / `zlib 1.3` pinned); `CProcessingThreadPool` guards shared workers with `TryEnterCriticalSection` direct-thread fallback and stops cleanly during shutdown before `GdiplusShutdown()`. `DesktopWallpaper` strips trailing separators from `WallpaperPath` and preserves existing Windows `WallpaperStyle`/`TileWallpaper`. `CMainDlg::OnPaint` double-buffers into an offscreen memory DC, handles `WM_CTLCOLORDLG` and pre-first-paint background fill with `ColorBackground()` (eliminating grey flash on open), defers fullscreen `SW_SHOW` until positioned, and flushes `AdjustWindowToImage` synchronously to avoid zoom step flicker. Headless `/converttojpeg` CLI mode bypasses the single-instance mutex and GUI, forces portable sRGB output via `ICCProfileTransform::ForceSRGBOutput(true)`, normalizes EXIF orientation to upright (`1`), avoids overwrites via bounded numbered suffixes, and supports `/quiet` (`/silent`) scripting. `WindowsTheme` dynamically loads `uxtheme.dll` (ordinals 133/135/136) and `dwmapi.dll` (`DwmSetWindowAttribute`) via `LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_SYSTEM32)` to support Windows 10/11 dark title bars/context menus (live-refreshed on `WM_SETTINGCHANGE` `ImmersiveColorSet`) and Windows 11 non-client Mica/Mica Alt/Acrylic backdrops while keeping `_WIN32_WINNT 0x0501` compatibility. `CTitleBarPanel`/`CTitleBarPanelCtl` add toggleable transparent title bar mode (`Ctrl+Shift+F11` / `IDM_TRANSPARENT_TITLE_BAR`) with `WM_NCCALCSIZE` frame removal and resize/drag `WM_NCHITTEST` handling.

## 7. Alternatives Considered

- **English primary vs Japanese primary docs:** Recorded in [ADR-0001](../decisions/0001-english-primary-japanese-secondary-language-policy.md).
- **Retaining 500M px cap & pinned codec binaries vs raising limits / auto-bumping submodules:** Recorded in [ADR-0002](../decisions/0002-x64-avx2-500m-pixel-cap-and-bundled-library-constraints.md).
- **CodeQL Advanced Setup (`windows-2022`) vs GitHub Default Setup (Linux):** Recorded in [ADR-0003](../decisions/0003-windows-codeql-advanced-setup-and-ci-modernization.md).
- **Universal x64 SSE2 baseline + runtime AVX2 dispatch vs global `/arch:AVX2`:** Recorded in [ADR-0005](../decisions/0005-universal-x64-sse2-baseline-with-runtime-avx2-dispatch.md).

## 8. Migration, Rollout, and Rollback

- **Rebuilding `libjxl`:** Always check out `brotli v1.2.1` inside `extras/third_party/libjxl/third_party/brotli` before invoking `extras/scripts/build-libjxl.bat`; commit only rebuilt DLLs.
- **Rebuilding `mimalloc`:** Build static `/MT` Ninja `x64-Release` with `-DMI_OVERRIDE=ON -DMI_BUILD_SHARED=OFF -DMI_BUILD_TESTS=OFF -DMI_BUILD_OBJECT=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` and copy to `src/JPEGView/mimalloc/lib64/mimalloc.lib`.
- **Releases:** Strict SemVer tags (`vMAJOR.MINOR.PATCH` or `vMAJOR.MINOR.PATCH-<prerelease>`, with numeric components in `0..65535`) trigger `.github/workflows/release.yml` automatically on tag push (or manual `workflow_dispatch` with optional `dry_run`). The workflow uses `extras/scripts/release_version.py` to validate the tag and inject versions into `src/JPEGView/resource.h` and `src/JPEGView/JPEGView.rc` (CRLF-safe), builds `Release|x64` (`JPEGView` + `WICLoader`), verifies all 15 bundled x64 runtime DLLs and compiled `JPEGView.exe` PE `VersionInfo`, packages `JPEGView-nt-<version>_x64.zip` with a `.sha256` checksum, publishes the GitHub Release with hybrid `CHANGELOG.txt` + auto-generated PR notes (marking hyphenated tags as pre-release), and runs a follow-up `sync-version-pr` job to open or update a PR syncing version metadata back to protected `master`. Local tag creation uses `release.ps1` (`-Version`, `-Remote origin`, `-UpdateFiles`, `-DryRun`, `-NoPush`), and local packaging uses `create-release-zip.ps1`. Rollback uses standard `git revert` via pull request on protected `master`.
