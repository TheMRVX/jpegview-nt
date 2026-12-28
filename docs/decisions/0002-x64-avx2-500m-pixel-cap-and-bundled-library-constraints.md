---
status: accepted
date: 2026-12-28
---

# Retain x64 AVX2 Target, 500M Pixel Cap, and Pinned Codec Constraints

## Context and Problem Statement

Several upstream PRs and automated dependency tools propose raising `MAX_IMAGE_PIXELS` to `65535 * 65535`, updating submodules (`libpng-apng`, `zlib`, `libjxl`/`brotli`), or keeping legacy Win32/XP fallbacks. In `jpegview-nt`, these areas carry known integer-overflow, CVE, and regression hazards.

## Decision Drivers

- Prevent 32-bit `stride * height` integer wraparound inside decoders and GDI/DIB allocations.
- Keep CVE fixes active (`brotli v1.2.1` for CVE-2026-111497, `dcraw` disabled on x64, SVG `<image>` disabled).
- Preserve working APNG playback and reproducible Windows DLL packaging.

## Considered Options

- Keep 500M px x64 cap, pinned codec versions, and manual DLL rebuilds
- Raise `MAX_IMAGE_PIXELS` to `65535 * 65535` and enable Dependabot `gitsubmodule` auto-bumps

## Decision Outcome

Chosen option: "Keep 500M px x64 cap, pinned codec versions, and manual DLL rebuilds", because decoder internals still compute byte sizes in 32-bit integers above ~536M pixels, `libpng-apng` 1.6.54/1.6.58 regress APNG playback, `zlib` 1.3.2 breaks `Z_SOLO`, and `libjxl v0.12.0` pins vulnerable `brotli v1.2.0`.

### Consequences

- Good, because integer wraparound, known CVEs, and broken APNG builds are prevented by policy.
- Good, because Dependabot stays focused on `github-actions` without opening broken submodule PRs.
- Bad, because images above 500M pixels remain rejected until all decoder paths are audited for 64-bit size math, and `libjxl` rebuilds require checking out `brotli v1.2.1` manually.

### Confirmation

Enforced by `.agents/rules/critical-modules.md`, `.github/dependabot.yml` (omitting `gitsubmodule`), `src/JPEGView/MaxImageDef.h`, and PR review.

## Pros and Cons of the Options

### Keep 500M px x64 cap, pinned codec versions, and manual DLL rebuilds

- Good, because memory safety, CVE patches, and APNG behavior remain verified.
- Bad, because codec updates require deliberate manual rebuilds on Windows.

### Raise `MAX_IMAGE_PIXELS` to `65535 * 65535` and enable Dependabot `gitsubmodule` auto-bumps

- Good, because ultra-large images and newer tags are accepted automatically.
- Bad, because it risks 32-bit overflow crashes, regresses APNG, and can silently revert `brotli` to `v1.2.0`.
