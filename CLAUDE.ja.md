> **Language Notice**: Primary governance is [AGENTS.md](AGENTS.md) and technical details live in [docs/specs/TECHNICAL-SPEC.md](docs/specs/TECHNICAL-SPEC.md) (see also [CLAUDE.md](CLAUDE.md)).
> This Japanese copy is preserved as a secondary (#2) reference.
> Fork lineage: `TheMRVX/jpegview-nt` -> `aviscaerulea/jpegview-nt` -> `sylikc/jpegview` (`v1.3.46.0` / `master`).

# CLAUDE.md

This file provides guidance to AI coding assistants when working with code in this repository.

> **Language Policy**: English is the primary (#1) language across documentation, INI config templates, scripts, and source comments. Japanese is preserved as the secondary (#2) language (`README.ja.md`, `CLAUDE.ja.md`, `src/JPEGView/Config/doc/JPEGView.ja.ini`, and bilingual comments where Japanese comments existed previously). Do **not** remove UI translation files in `src/JPEGView/Config/language/`.

## Fork Lineage

- **This repository**: `TheMRVX/jpegview-nt`
- **Parent fork**: `aviscaerulea/jpegview-nt` (120 commits ahead of `sylikc/jpegview:master`, 0 behind)
- **Original upstream**: `sylikc/jpegview` (`v1.3.46.0` / `master`, commit `efd55a1`)

See [CHANGELOG.txt](CHANGELOG.txt) for a concise summary of post-`v1.3.46` upstream commits and fork changes.

## Major Changes from `sylikc/jpegview`

| Commit | Summary |
|---|---|
| `c5df10f` | Visual Studio 2026 (`PlatformToolset` `v145`) build support |
| `7ab814f` | WIC fallback on HEIC decode failure (`libheif` failure -> WIC retry) |
| `1747389` | Updated `libheif` v1.19.8, `libavif` v1.3.0, `dav1d` v1.5.1, `libde265` v1.0.16 |
| `c223b7b` | Enabled `/arch:AVX2` in `Release\|x64` |
| `42d271b` | Removed legacy VS2017-compatible solution/project files |
| `90b4a75` | Performance optimizations: raised thread pool cap, integer `AlphaBlendBackground`, fixed AVX2 ISA mismatch |
| `6c5b2a7` | Replaced CPUID core detection with Windows `GetLogicalProcessorInformation` API (AMD Ryzen fix) |
| `f6ce1a8` | Updated fork version strings and added `Copyright 2026 nikai` |
| `c97922f` | Updated third-party submodules (`libpng`, `zlib`, `libwebp`, `lcms2` binary updates followed later; see table below) |
| `5715140` | Expanded max threads (16 -> 64), AVIF decoder thread limit, `mimalloc` integration |
| `d2da9ca` | Added HEIF decoder parallelization using `CPUCoresUsed` |
| `86f89af` | Switched CPU core detection to logical core count (`ProcessorMask` bit count) |
| `497fec1` | Unified `Release\|x64` optimizations (`StringPooling`, `FunctionLevelLinking`, `IntrinsicFunctions`, `OptimizeReferences`, `EnableCOMDATFolding`) and disabled `WICLoader` PDB |
| `5a87d08` | Checked in `src/JPEGView/mimalloc/lib64/mimalloc.lib` for clean builds |
| `90f725c` | Reorganized `Config/` into `Config/language/` and `Config/doc/` |
| `1c20d8e` | Added SVG/SVGZ rendering support (`lunasvg` + `zlib`, max 50 MB x64 / 20 MB x86) |
| `382b717` | Configurable bidirectional read-ahead caching (`ReadAheadBuffers`, 2..8, default 5) |
| `5ce639d` | Fixed thread race conditions in AVIF/JXL/PNG/WebP decoders |
| `0a2bee0` | Removed temporary PDF preview feature (PDFium) added earlier in Feb 2026 |
| `255f105` | Fixed resource leaks, null dereferences, and UB (`new[]`/`delete[]` mismatch in `JXLWrapper`) |
| `d677ab6` | Fixed `ParameterDB` sharing violation on concurrent launches |
| `a56228f` | Migrated `stdext::hash_map` to `std::unordered_map` |
| `e223627` | Updated bundled `brotli` in `libjxl` to `v1.2.1` (CVE-2026-111497) |
| `878cd96` | Restored x64 `MAX_IMAGE_PIXELS` limit to 500M px (32-bit stride overflow guard) |
| `9492cf2` | Disabled `<image>` elements in SVG (blocks SMB/NTLM leaks & `stb_image` CVEs) |
| `e52a4fb` | Added EXIF thumbnail bounds checks |
| `c0a780b` | Fixed invalid `longjmp` on PNG decode failure |
| `beaec0e` | Disabled legacy `dcraw` fallback path for RAW |
| `5afc5f8` | Updated `libheif` 1.23.7 and `libde265` 1.1.3 |
| `0ca2189` | Updated `LibRaw` 0.22.3 |
| `50f2860` | Rebuilt static `libwebp` at 1.6.0 |

### Third-Party Library Versions

| Library | Upstream (`sylikc`) | Bundled Binary | Notes |
|---|---|---|---|
| **libjpeg-turbo** | 2.1.91 | **3.2.0** | Major upgrade, perf improvements, TurboJPEG leak fix |
| **libpng-apng** | 1.6.40 | **1.6.40** | Retained intentionally. Submodule is 1.6.54, but APNG playback breaks when rebuilt with 1.6.54/1.6.58 APNG patches |
| **zlib** | 1.3 | **1.3** | Retained alongside `libpng-apng`. Submodule is 1.3.1.2; 1.3.2 fails to compile with libpng's `Z_SOLO` VS project |
| **libwebp** | 1.3.2 | **1.6.0** | AVX2/SSE2 optimizations; static lib rebuilt at 1.6.0 |
| **libjxl** | 0.9-snapshot | **0.12.0** | 4 CVE fixes and decode perf improvements |
| **brotli** (in `libjxl`) | 1.0.9 | **1.2.1** | Fixes CVE-2026-111497 (decoder buffer overflow) |
| **libheif** | 1.19.8 | **1.23.7** | Numerous CVE/advisory fixes (incl. grid deadlock, `iref` recursion, `unci` OOB read) and faster `unci` loading |
| **libde265** | 1.0.16 | **1.1.3** | 8 CVE fixes, ~8% faster x86 decode, VUI SPS regression fix, 10bit+ 4:2:0 uninitialized heap fix |
| **libavif** | 1.3.0 | **1.4.2** | Robustness fixes, 16-bit AVIF support |
| **dav1d** | 1.5.1 | **1.5.4** | Multithreaded scheduling improvements |
| **LibRaw** | 0.21.1 | **0.22.3** | DNG 1.7 support, 6 TALOS fixes, CVE-2026-88387 and hardening |
| **lcms2** | 2.15 | **2.19.1** | Security fixes, CMake build support |
| **lunasvg** | - | **(static link)** | SVG renderer (`plutovg` + `zlib`) |

## Build

- **Platform**: Windows 10/11 (x64) — Linux cannot natively compile the Win32/WTL/ATL binary.
- **IDE**: Visual Studio 2022 or Visual Studio 2026.
- **PlatformToolset**: `.vcxproj` files pin `v143`. On VS2026/Build Tools 18 without `v143`, pass `/p:PlatformToolset=v145` (`stdext::hash_map` is already migrated to `std::unordered_map`).
- **GitHub Actions runner**: Pinned to `windows-2022` (because `windows-latest` ships VS2026 without `v143`; can move back once `v145` release builds are verified).
- **Solution**: `src/JPEGView.sln`
- **Target configuration**: `Release|x64`
- **C++ standard**: C++17
- **CRT linkage**: `/MT` (static) for main executable, `/MD` (dynamic) for prebuilt DLLs
- **Instruction set**: `/arch:AVX2` enabled in `Release|x64`

To rebuild third-party libraries, use `extras/scripts/build-*.bat` (requires NASM, CMake, Python, meson, ninja, and Visual Studio).

**Important — `brotli` before rebuilding `libjxl`**: `libjxl v0.12.0` pins `brotli v1.2.0`, which is vulnerable to CVE-2026-111497. Running `git submodule update --recursive` reverts `brotli` to `v1.2.0`, and `build-libjxl.bat` does not switch it. Always check out `v1.2.1` first:

```bash
git -C extras/third_party/libjxl/third_party/brotli fetch origin tag v1.2.1 --no-tags
git -C extras/third_party/libjxl/third_party/brotli checkout v1.2.1
```

Do not commit the resulting dirty `libjxl` submodule pointer; only commit the rebuilt DLLs.

**Always build via the solution file (`src/JPEGView.sln`)**. Building `src/JPEGView/JPEGView.vcxproj` directly leaves `$(SolutionDir)` unset and breaks the post-build event.

Example build command (omit `/p:PlatformToolset=v145` when `v143` is installed):

```pwsh
pwsh -Command "Enable-VSDev; msbuild src/JPEGView.sln /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v145 /t:Rebuild /m:8 /v:minimal /nologo"
```

### Task Runner (`go-task`)

Common commands are defined in `Taskfile.yml`:

```bash
task clean                                    # Remove build outputs and intermediate files
task build                                    # Rebuild Release|x64
task release VERSION=1.3.46.0-20260215.1      # Run release.ps1
```

### `mimalloc` Integration

JPEGView links `mimalloc` statically to reduce allocator overhead and multi-threaded contention.

#### Rebuilding `mimalloc`

1. Clone `https://github.com/microsoft/mimalloc.git`.
2. Configure an `x64-Release` Ninja build with:

   ```json
   {
     "name": "x64-Release",
     "generator": "Ninja",
     "configurationType": "Release",
     "inheritEnvironments": ["msvc_x64_x64"],
     "buildRoot": "${projectDir}\\out\\build\\${name}",
     "installRoot": "${projectDir}\\out\\install\\${name}",
     "cmakeCommandArgs": "-DMI_OVERRIDE=ON -DMI_BUILD_SHARED=OFF -DMI_BUILD_TESTS=OFF -DMI_BUILD_OBJECT=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded",
     "buildCommandArgs": "",
     "ctestCommandArgs": ""
   }
   ```

   - `MI_OVERRIDE=ON`: overrides `malloc`/`free`/`new`/`delete`
   - `MI_BUILD_SHARED=OFF`: static library
   - `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`: matches `/MT`
3. Build in Visual Studio (`out/build/x64-Release/mimalloc.lib`, ~811 KB).
4. Copy `mimalloc.lib` into `src/JPEGView/mimalloc/lib64/`.

#### Project Configuration (Already Applied in `Release|x64`)

- **AdditionalDependencies**: `mimalloc.lib;...` (listed first)
- **AdditionalOptions**: `/INCLUDE:mi_version` (ensures allocator overrides link in)

## Architecture

### Projects

| Project | Output | Purpose |
|---|---|---|
| `JPEGView` | EXE | Main image viewer application |
| `WICLoader` | DLL (delay-load) | Fallback decoder via Windows Imaging Component |

### Image Loading Pipeline

```text
User opens file
  -> FileList (directory enumeration)
  -> JPEGProvider (cache management + read-ahead)
  -> ImageLoadThread (async worker thread)
  -> GetImageFormat() (magic-byte detection)
  -> ProcessRead*Request() (format-specific decoder dispatch)
  -> CJPEGImage (raw pixels + EXIF metadata)
  -> WM_IMAGE_LOAD_COMPLETED -> MainDlg
  -> GetDIB() (on-demand SIMD processing for display)
```

### Format Wrappers

Prebuilt external DLLs are delay-loaded only when needed.

| Wrapper | Library | Formats | Delay-load |
|---|---|---|---|
| `TJPEGWrapper` | libjpeg-turbo | JPEG | No (static) |
| `PNGWrapper` | libpng-apng | PNG, APNG | No (static) |
| `WEBPWrapper` | libwebp | WebP | No (static) |
| `JXLWrapper` | libjxl | JPEG XL | Yes |
| `HEIFWrapper` | libheif + libde265 | HEIF/HEIC | Yes |
| `AVIFWrapper` | libavif + dav1d | AVIF | Yes |
| `RAWWrapper` | LibRaw | Camera RAW | Yes |
| `SvgReader` (`SVGWrapper`) | lunasvg + zlib | SVG, SVGZ | No (static) |
| `PsdReader` | Built-in | PSD/PSB | No |
| `ReaderBMP` / `ReaderTGA` | Built-in | BMP, TGA | No |

### Fallback Chains

- **HEIF**: `libheif` -> **WIC** (`ProcessReadWICRequest`)
- **AVIF**: `libavif` -> `libheif` -> WIC
- **JPEG**: TurboJPEG -> GDI+
- **BMP**: `CReaderBMP` -> GDI+
- **Others**: GDI+

### Key Files

| File | Purpose |
|---|---|
| `JPEGView.cpp` | Entry point, CLI parsing, single-instance handling |
| `MainDlg.cpp/h` | Main WTL window and message routing |
| `JPEGProvider.cpp/h` | LRU image cache and async read-ahead orchestration |
| `ImageLoadThread.cpp/h` | Async decoding thread, format detection, and dispatch |
| `JPEGImage.cpp/h` | Decoded image representation (pixels + metadata) |
| `BasicProcessing.cpp/h` | SIMD pixel processing (SSE2/AVX2) |
| `SettingsProvider.cpp/h` | INI configuration loader |
| `FileList.cpp/h` | Directory enumeration and sorting |

### UI Framework

Built on Windows Template Library (WTL). UI panels (processing, rotation, crop, perspective correction, etc.) are managed via `Panel` / `PanelMgr`.

### Threading Model

- `ImageLoadThread` (derived from `CWorkThread`): async image loading.
- `ProcessingThreadPool`: parallel image processing using logical core count (configurable via `CPUCoresUsed`, 1..64, 0 = auto-detect logical cores).
- AVIF decoder thread count follows `CPUCoresUsed`.
- HEIF decoder max decoding threads follows `CPUCoresUsed` via the C API `heif_context_set_max_decoding_threads`.
- Parallel alpha blending (`AlphaBlendBackgroundParallel`, shared across WebP/PNG/JXL/AVIF/HEIF/QOI, up to 8 threads for >= 100k pixels).
- Bidirectional read-ahead buffering (`ReadAheadBuffers`, 2..8, default 5).

### Performance Optimization Layers

1. **SIMD (`BasicProcessing.cpp`, `ApplyFilterAVX.cpp`)**: SSE2 (8 px) / AVX2 (16 px) convolution filters, 14-bit fixed-point arithmetic, 32x32 block rotation, combined Y-direction filtering for downsampling (`SampleDown_HQ_SIMD`).
2. **Multithreading (`ProcessingThreadPool.cpp`, `AVIFWrapper.cpp`)**: Horizontal strip splitting aligned to 16 px (AVX2) / 8 px (SSE), using logical cores up to 64, single-threaded below 100k pixels or height <= 12, strip caps sized for L2/L3 cache locality.
3. **Bidirectional Read-Ahead (`JPEGProvider.cpp`)**: Splits free buffers 75% forward / 25% backward (`FORWARD` / `BACKWARD`; `TOGGLE` skips bidirectional read-ahead and drops cache for fast A/B switching), pre-running decode + resize/processing on background threads.
4. **Async Loading (`ImageLoadThread.cpp`)**: Magic-byte format detection and `WM_IMAGE_LOAD_COMPLETED` notifications (or `WaitForSingleObject` blocking when required).
5. **LRU Cache (`JPEGProvider.cpp`)**: Timestamp-based eviction reserving one slot for read-ahead, plus `FreeAllPossibleMemory()` retry on OOM.
6. **On-Demand `GetDIB()` (`JPEGImage.cpp`)**: Two-level cache (`m_pDIBPixels` resampled, `m_pDIBPixelsLUTProcessed` LUT-applied). Priority: cache hit -> incremental pan (`ResampleWithPan`) -> LUT-only reapply -> full SIMD resample.

All layers work on top of `mimalloc` to minimize allocation and locking overhead across threads.

## Third-Party Libraries & Config

- Prebuilt DLLs live under `src/JPEGView/lib*`; sources are tracked as git submodules under `extras/third_party/`.
- Rebuild scripts live in `extras/scripts/build-*.bat`.
- Config files: `src/JPEGView/Config/JPEGView.ini` (global, English comments), `src/JPEGView/Config/JPEGView.ini.tpl` (user template, English comments), `src/JPEGView/Config/doc/JPEGView.ja.ini` (Japanese-commented reference), `KeyMap.txt.default`, and 28 UI translations in `src/JPEGView/Config/language/strings_*.txt`.
