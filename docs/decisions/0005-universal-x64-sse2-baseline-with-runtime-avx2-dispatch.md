---
status: accepted
date: 2026-12-29
---

# Use Universal x64 SSE2 Baseline with Runtime AVX2 Dispatch

## Context and Problem Statement

QA testing of `v1.4.0-rc.1` on an Intel Celeron N4020 (Windows 10 Enterprise LTSC 21H2 x64, SSE4.2, without AVX/AVX2) failed immediately before `wWinMain` with `0xC000001D` (`STATUS_ILLEGAL_INSTRUCTION`) inside `.CRT$XCU` static initializers executing `vpxor xmm0, xmm0, xmm0`.

Inspection showed the root cause was global `/arch:AVX2` (`<EnableEnhancedInstructionSet>AdvancedVectorExtensions2</EnableEnhancedInstructionSet>`) in `Release|x64` of both `src/JPEGView/JPEGView.vcxproj` and `src/WICLoader/WICLoader.vcxproj`. However:

- `JPEGView` already performs runtime CPU detection (`Helpers::ProbeCPU()` / `ProbeSSEorAVX2()`) and isolates AVX2 resampling kernels in `src/JPEGView/ApplyFilterAVX.cpp` with per-file `/arch:AVX2`.
- All bundled static libraries (`mimalloc`, `lunasvg`, `plutovg`, `libpng16`, `zlib`) emit zero AVX opcodes, and SIMD-accelerated codecs (`libjpeg-turbo`, `libwebp`, `dav1d`, `libjxl`, `lcms2`, `libheif`, `libraw`) use runtime CPUID dispatch.

## Decision Drivers

- Run a single portable `x64` package cleanly on all 64-bit Windows 10/11 CPUs (including Atom/Celeron/Pentium and older x64 chips without AVX/AVX2).
- Retain full AVX2 resampling acceleration on AVX2-capable CPUs without shipping duplicate release archives.
- Prevent accidental reintroduction of global `/arch:AVX2` via automated CI checks.

## Considered Options

- Single universal `x64` SSE2-baseline build with per-file `/arch:AVX2` on `ApplyFilterAVX.cpp` and runtime CPUID dispatch
- Separate `x64` (SSE2) and `x64-avx2` release archives
- Keep global `/arch:AVX2` requirement and update documentation only

## Decision Outcome

Chosen option: "Single universal `x64` SSE2-baseline build with per-file `/arch:AVX2` on `ApplyFilterAVX.cpp` and runtime CPUID dispatch", because it eliminates startup crashes on non-AVX2 x64 CPUs with a single release artifact while preserving AVX2 acceleration in `ApplyFilterAVX.cpp` and runtime-dispatched codec libraries.

This decision **partially supersedes only the global `/arch:AVX2` target aspect** of [ADR-0002](0002-x64-avx2-500m-pixel-cap-and-bundled-library-constraints.md). All ADR-0002 security and library invariants remain strictly in effect:

- x64 `MAX_IMAGE_PIXELS` remains 500M px.
- SVG `<image>` sanitization remains enabled.
- `dcraw` remains disabled on x64.
- `libpng-apng 1.6.40` / `zlib 1.3` and `brotli v1.2.1` remain pinned.

### Consequences

- Good, because `JPEGView.exe` and `WICLoader.dll` launch cleanly on any SSE2-capable x64 CPU (Windows 10/11 mandates SSE2).
- Good, because AVX2-capable CPUs continue to execute `ApplyFilter_AVX` via runtime `CPUID` + `XGETBV` detection (now properly cached in `Helpers::ProbeCPU()`).
- Good, because users download a single `JPEGView-nt-<version>_x64.zip` package matching `doc/readme.html`.
- Bad, because general scalar/loop C++ code outside `ApplyFilterAVX.cpp` compiles for SSE2 rather than AVX2 auto-vectorization (negligible compared to decoder libraries and SIMD kernels).

### Confirmation

Enforced automatically by `extras/scripts/verify_sse2_baseline.py` in both `.github/workflows/build-release-x64.yml` and `.github/workflows/release.yml`, verifying MSBuild XML settings and scanning AMD64 COFF executable sections of every compiled `Release|x64` `.obj` file (`ApplyFilterAVX.obj` must emit `vzeroupper`; all other `.obj` files must emit zero `vzeroupper` and `vpxor xmm0` instructions).

## Pros and Cons of the Options

### Single universal `x64` SSE2-baseline build + runtime AVX2 dispatch

- Good, because one ZIP works across all x64 Windows 10/11 machines while keeping AVX2 performance on supported CPUs.
- Bad, because non-kernel C++ code loses minor AVX2 auto-vectorization opportunities.

### Separate `x64` (SSE2) and `x64-avx2` release archives

- Good, because AVX2 users retain global `/arch:AVX2` compiler output.
- Bad, because it doubles release build time, packaging complexity, and user download confusion for minimal real-world gain.

### Keep global `/arch:AVX2` requirement

- Good, because zero project edits are needed.
- Bad, because Intel Celeron/Pentium and pre-Haswell CPUs crash before `wWinMain` with `0xC000001D`.
