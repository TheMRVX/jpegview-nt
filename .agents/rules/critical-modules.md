---
trigger: glob
globs: "src/JPEGView/*Wrapper.*,src/JPEGView/EXIFReader.*,src/JPEGView/Reader*.*,src/JPEGView/ProcessingThreadPool.*,src/JPEGView/BasicProcessing.*,src/JPEGView/ApplyFilterAVX.*,src/JPEGView/ImageLoadThread.*,src/JPEGView/ParameterDB.*,src/JPEGView/MaxImageDef.h,src/WICLoader/**"
description: Mandatory acceptance-criteria and memory-safety guardrails for untrusted-image parsers, SIMD/thread-pool code, WIC boundaries, and security-sensitive modules.
---

# Critical Module Guardrails

When modifying files matched by this rule:

1. Require a formal `AC-ID` table (`P0`/`P1`) covering Happy Path, Boundary/Error, and Negative conditions before writing implementation code.
2. Every `P0` row in the `AC-ID` table must map to a verifiable build/CI check or named test covering boundary and negative conditions; happy-path-only validation is rejected.
3. Document every buffer-length invariant, pointer-bounds check, `new[]`/`delete[]` ownership boundary, `longjmp`/SEH constraint, and SIMD alignment assumption with an explicit inline comment.
4. Preserve safety invariants recorded in `docs/decisions/0002-x64-avx2-500m-pixel-cap-and-bundled-library-constraints.md` (`MAX_IMAGE_PIXELS` 500M px cap on x64, SVG `<image>` sanitization, `dcraw` disabled on x64, `brotli v1.2.1` CVE-2026-111497 pin, `libpng-apng 1.6.40` / `zlib 1.3` APNG pin).
5. Do not modify `WICLoader` DLL ABIs, INI contracts, or bundled third-party library versions without updating `docs/specs/TECHNICAL-SPEC.md` and adding or superseding an ADR in `docs/decisions/`.
