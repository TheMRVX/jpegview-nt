---
title: "JPEGView-nt — Product Specification"
status: approved
owner: "TheMRVX"
last_updated: 2026-12-29
related_specs: []
---

# JPEGView-nt — Product Specification

## Context and Problem Statement

Windows users need a lightweight, portable, keyboard-first image viewer that opens large modern image formats (HEIC/HEIF, AVIF, JPEG XL, WebP, SVG, Camera RAW) instantly without installing heavy runtimes or sacrificing privacy and security. The upstream `sylikc/jpegview` repository (`master` at `efd55a1`, July 2024) no longer receives active updates, leaving codec vulnerabilities, Windows 11 compatibility gaps, and multi-core/AVX2 bottlenecks unresolved.

`TheMRVX/jpegview-nt` builds on `aviscaerulea/jpegview-nt` (120 commits ahead of `sylikc/jpegview:master`) to maintain a secure, fast, English-primary Windows image viewer with structured upstream issue and PR integration.

## Goals

- Open and browse common, modern, vector, and Camera RAW image formats quickly with low memory overhead and bidirectional read-ahead caching.
- Provide instant on-demand image adjustments (sharpness, contrast, gamma, color balance, rotation, crop, perspective correction) and slideshow playback.
- Run portably straight from an extracted folder with zero installation required (`StoreToEXEPath=true` by default).
- Ship up-to-date, security-hardened third-party decoders with safe bounds checks and SVG external-resource isolation.
- Support 28+ UI languages via Windows locale auto-detection while keeping English as the primary (#1) language for documentation, configuration comments, scripts, and developer notes (Japanese retained as #2).

## Non-Goals

- 32-bit (`Win32` / x86) binaries or Windows XP/7/8 support.
- WiX MSI installer packages (portable ZIP distribution only).
- Native Windows on ARM64 binaries (unless separately approved under Issue `#22`).
- Rendering external files or embedded `data:` raster images inside `<image>` tags in SVGs (disabled intentionally for security).
- Built-in PDF document viewing (previously prototyped with PDFium and removed).

## User Journeys

1. **Instant Folder Browsing:** User opens an image via drag-and-drop or Explorer "Open with", then navigates forward/backward with arrow keys or mouse wheel while read-ahead pre-decodes neighboring images.
2. **Zoom & Adjust:** User toggles fit-to-screen vs 1:1 (`Space`), zooms (`Ctrl + Up/Down`), opens the navigation panel (`Ctrl + N`) or fullscreen (`F11`), adjusts contrast/sharpness/rotation, and copies (`Ctrl + C`) or saves (`Ctrl + S`) the result.
3. **Portable Configuration:** User customizes `JPEGView.ini` and `KeyMap.txt` beside `JPEGView.exe`, selecting `Language`, `CPUCoresUsed`, and `ReadAheadBuffers` without touching `%APPDATA%` or the registry.
4. **Safe Fallback Decoding:** When a primary codec (e.g., `libheif`) fails on a specific file, JPEGView-nt transparently falls back to Windows Imaging Component (WIC) where supported.

## Acceptance Criteria

- Portable ZIP launches directly on 64-bit Windows 10/11 (any x64/SSE2 CPU, with automatic runtime AVX2 acceleration when supported) and saves settings alongside `JPEGView.exe` by default.
- Built-in and WIC/RAW formats open and cycle within the same folder without crashing on malformed headers or exceeding the 500M-pixel x64 safety cap.
- SVG/SVGZ files render vector graphics only; `<image>` references never trigger SMB/NTLM network requests or `stb_image` decoding.
- All documentation, INI templates, scripts, and GitHub workflows default to English (#1) with Japanese (#2) preserved intact.
- Releases and PRs build cleanly via `windows-2022` GitHub Actions (`Build x64 (Release)` and `CodeQL`).
