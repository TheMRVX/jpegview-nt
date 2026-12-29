---
title: "System Architecture"
status: approved
owner: "TheMRVX"
last_updated: 2026-12-29
related_specs:
  - docs/specs/TECHNICAL-SPEC.md
---

# System Architecture

Text-based C4 and pipeline diagrams maintained in Git alongside source code.

## Level 1: System Context

```mermaid
C4Context
  title System Context Diagram — JPEGView-nt

  Person(user, "User", "Windows 10/11 desktop user viewing and adjusting images")
  System(jpegview, "JPEGView-nt", "Portable x64 C++17/WTL image viewer with SSE2 + runtime AVX2 SIMD and multithreading")
  System_Ext(winos, "Windows 10/11 OS", "Win32, GDI+, Windows Imaging Component (WIC), Explorer shell, system fonts")
  System_Ext(fs, "Local / Network Storage", "Image folders, JPEGView.ini, KeyMap.txt, parameter DB")

  Rel(user, jpegview, "Opens, browses, zooms, adjusts, and saves images")
  Rel(jpegview, winos, "Renders UI and delegates fallback decoding via WIC/GDI+")
  Rel(jpegview, fs, "Reads images, persists portable INI settings and parameter DB")
```

## Level 2: Containers

```mermaid
C4Container
  title Container Diagram — JPEGView-nt Portable Package

  Person(user, "User", "Desktop operator")

  System_Boundary(pkg, "JPEGView-nt Portable Folder") {
    Container(exe, "JPEGView.exe", "C++17, WTL, /MT, SSE2 + runtime AVX2", "Main GUI, cache, async loader, SIMD processing, static decoders (TurboJPEG, libpng-apng, zlib, libwebp, lunasvg, mimalloc)")
    Container(wic, "WICLoader.dll", "C++, Delay-Loaded DLL", "Decoupled Windows Imaging Component fallback decoder")
    Container(codecs, "Delay-Loaded Codec DLLs", "C/C++ (/MD)", "libjxl/brotli, libheif/libde265, libavif/dav1d, LibRaw, lcms2, MSVC CRT")
    ContainerDb(cfg, "Config & Localization", "INI / TXT / HTML", "JPEGView.ini, JPEGView.ini.tpl, KeyMap.txt, Config/language/strings_*.txt, Config/doc/")
  }

  System_Ext(winos, "Windows APIs", "Win32, GDI+, WIC COM interfaces")

  Rel(user, exe, "Launches and interacts")
  Rel(exe, wic, "Delay-loads on WIC fallback")
  Rel(exe, codecs, "Delay-loads on JXL/HEIF/AVIF/RAW/ICC")
  Rel(exe, cfg, "Reads/writes settings and UI strings")
  Rel(wic, winos, "Calls IWICImagingFactory")
  Rel(exe, winos, "Calls Win32 / GDI+ / GetLogicalProcessorInformation")
```

## Image Loading Pipeline

```mermaid
flowchart LR
  Open["User Opens File"] --> FileList["FileList (directory scan & sort)"]
  FileList --> Provider["JPEGProvider (LRU cache & read-ahead)"]
  Provider --> Loader["ImageLoadThread (async worker)"]
  Loader --> Detect["GetImageFormat() (magic bytes)"]
  Detect --> Dispatch["ProcessRead*Request() (decoder / fallback)"]
  Dispatch --> Image["CJPEGImage (pixels + EXIF)"]
  Image --> Notify["WM_IMAGE_LOAD_COMPLETED -> MainDlg"]
  Notify --> DIB["GetDIB() (2-level cache + SIMD / LUT)"]
```

## Component Ownership

| Component | Path | Responsibility |
| --- | --- | --- |
| Entry point & CLI | `src/JPEGView/JPEGView.cpp` | Startup, command-line parsing, single-instance coordination |
| Main window & UI | `src/JPEGView/MainDlg.*`, `AboutDlg.*` | WTL message routing, dialogs, panel management |
| File enumeration | `src/JPEGView/FileList.*` | Directory listing, sorting, supported extension registry |
| Cache & read-ahead | `src/JPEGView/JPEGProvider.*` | LRU cache, bidirectional prefetch (`ReadAheadBuffers`) |
| Async loader | `src/JPEGView/ImageLoadThread.*` | Worker queue, magic-byte detection, decoder dispatch, fallbacks |
| Format wrappers | `src/JPEGView/*Wrapper.*`, `Reader*.*`, `PSDWrapper.*` | Codec isolation, bounds checks, ownership boundaries |
| Image & SIMD pipeline | `src/JPEGView/JPEGImage.*`, `BasicProcessing.*`, `ApplyFilterAVX.*`, `ProcessingThreadPool.*` | Resampling, LUT/LDC, rotation, AVX2/SSE2 parallel strips |
| Settings & persistence | `src/JPEGView/SettingsProvider.*`, `ParameterDB.*`, `NLS.*` | INI loading, parameter DB locking, UTF-8 string tables |
| WIC fallback DLL | `src/WICLoader/` | Delay-loaded Windows Imaging Component bridge |
