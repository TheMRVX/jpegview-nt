# JPEGView-nt

[![English](https://img.shields.io/badge/lang-English-blue)](README.md)
[![日本語](https://img.shields.io/badge/lang-日本語-red)](README.ja.md)
[![Release](https://img.shields.io/github/v/release/TheMRVX/jpegview-nt)](https://github.com/TheMRVX/jpegview-nt/releases/latest)
[![License](https://img.shields.io/github/license/TheMRVX/jpegview-nt)](LICENSE)
[![Build](https://github.com/TheMRVX/jpegview-nt/actions/workflows/build-release-x64.yml/badge.svg)](https://github.com/TheMRVX/jpegview-nt/actions/workflows/build-release-x64.yml)

JPEGView-nt is a lean and fast image viewer for Windows. This repository (`TheMRVX/jpegview-nt`) is a fork of [aviscaerulea/jpegview-nt](https://github.com/aviscaerulea/jpegview-nt) (which is itself 120 commits ahead of [sylikc/jpegview](https://github.com/sylikc/jpegview) `v1.3.46.0` / `master`), with expanded format support, updated decoders, security fixes, and improved display speed. It can display HEIC/HEIF and SVG, and AVX2 instructions combined with multithreaded processing keep even large images responsive.

For the full history of upstream and fork changes, see [CHANGELOG.txt](CHANGELOG.txt).

## Features

- Formats: 23 built-in extensions including JPEG, PNG, WebP, HEIC/HEIF/HIF, AVIF, JPEG XL, SVG, ICO/WMF/EMF, and camera RAW
- Fast display: SIMD arithmetic, multithreaded processing, and a read-ahead cache working together
- Image adjustment: sharpness, color balance, contrast, rotation, and perspective while viewing
- Slideshow: plays the images in a folder one after another
- Portable operation: no installation required; run it straight from the extracted folder
- Multilingual UI: 29 languages, auto-detected from the Windows locale

### Supported Image Formats

| Category | Formats |
| --- | --- |
| Common | JPEG (jpg, jpeg, jfif), PNG (including APNG), GIF, BMP, TIFF |
| Modern | WebP, JPEG XL, HEIF/HEIC/HIF, AVIF, QOI |
| Vector | SVG, SVGZ |
| Other | TGA, PSD/PSB, ICO, WMF, EMF |
| Camera RAW | DNG, CR2/CR3, NEF, ARW, ORF, RW2, RAF, and more |
| Via WIC | WDP, HDP, JXR |

For the full list of supported camera models, see [LibRaw supported cameras](https://www.libraw.org/supported-cameras). Formats not listed above are still displayed through Windows Imaging Component when Windows itself supports them.

### Fork Lineage & Changes from Upstream

`TheMRVX/jpegview-nt` → forked from `aviscaerulea/jpegview-nt` → forked from `sylikc/jpegview` (`v1.3.46.0` / `master`, commit `efd55a1`).

| Category | Details |
| --- | --- |
| Formats | Added SVG/SVGZ display (`lunasvg` + `zlib`, with `<image>` elements sanitized). HEIC falls back to the built-in Windows decoder (WIC) when decoding fails |
| Performance | Enabled AVX2 instructions, raised the parallel processing limit to 64 logical cores, wired `CPUCoresUsed` into AVIF/HEIF decoders, parallelized alpha blending, and integrated `mimalloc` |
| Security & Stability | Fixed decoder thread races, `ProcessingThreadPool` edge-case hangs, `ParameterDB` sharing violations, PNG `longjmp` handling, EXIF thumbnail bounds checks, and legacy `dcraw` fallback |
| Dependencies | Updated libjpeg-turbo, libwebp, libjxl (with brotli 1.2.1), libheif, libde265, libavif, dav1d, LibRaw, and lcms2 |
| Language Priority | English is the primary (#1) language across documentation, INI templates, scripts, and source comments; Japanese is retained as secondary (#2) (`README.ja.md`, `CLAUDE.ja.md`, `src/JPEGView/Config/doc/JPEGView.ja.ini`) |

## Installation

### Requirements

- Windows 10/11, 64-bit
- A CPU with AVX2 support

### Steps

#### From the release ZIP

Download the ZIP from the [releases page](https://github.com/TheMRVX/jpegview-nt/releases/latest) and extract it anywhere. Run `JPEGView.exe` from the extracted folder as-is.

By default the settings are saved next to the executable, so do not place the folder under `Program Files`, where writing is not permitted.

#### Upstream Scoop Bucket (aviscaerulea/jpegview-nt)

The Scoop bucket below distributes the upstream `aviscaerulea/jpegview-nt` build rather than `TheMRVX/jpegview-nt`:

```shell
scoop bucket add aviscaerulea https://github.com/aviscaerulea/scoop-bucket
scoop install jpegview-nt
```

## Usage

Drag an image file onto `JPEGView.exe`, or pick `JPEGView.exe` from the Explorer "Open with" menu. You can then browse through the other images in the same folder in order.

The main key bindings are as follows.

| Input | Action |
| --- | --- |
| ← / → | Move to the previous or next image |
| Mouse wheel | Move to the previous or next image |
| Space | Toggle between fit-to-screen and actual size |
| Ctrl + ↑ / ↓ | Zoom in, zoom out |
| F11 | Toggle full screen |
| Ctrl + N | Toggle the navigation panel |
| Ctrl + C | Copy the image to the clipboard |
| Ctrl + S | Save the image |

Editing panels such as rotation, cropping, and perspective correction are opened from the navigation panel at the bottom of the window.

## Configuration

Settings are stored in `JPEGView.ini` next to the executable. Every entry carries an inline English comment; a Japanese-commented reference copy is preserved in `doc/JPEGView.ja.ini` (`src/JPEGView/Config/doc/JPEGView.ja.ini`).

| Key | Description |
| --- | --- |
| `StoreToEXEPath` | Where settings are saved. `true` for the folder holding the executable, `false` for the user application data folder |
| `CPUCoresUsed` | Number of CPU cores used for image processing. `0` auto-detects logical cores (or `1`..`64`) |
| `ReadAheadBuffers` | Number of read-ahead buffers (`2`..`8`, default `5`). Larger values speed up sequential browsing and use more memory |
| `Language` | UI language. `auto` follows the Windows locale |

Key bindings are changed in `KeyMap.txt`, located in the same folder.

## Limitations

- Only a 64-bit build is distributed; no 32-bit build and no MSI installer
- The application will not start on a CPU without AVX2 support
- The executable is not code-signed, so SmartScreen shows a warning on first launch
- Photos and other images embedded in an SVG are not shown, for security reasons
- The bundled documentation (`doc` folder) is from upstream and does not cover all fork changes

## Documentation & Governance

This repository follows a Spec-Driven Development (SDD) & Docs-as-Code layout:

- [AGENTS.md](AGENTS.md) — governance, build commands, and operational boundaries
- [docs/specs/PRODUCT-SPEC.md](docs/specs/PRODUCT-SPEC.md) — enduring product scope, non-goals, and acceptance criteria
- [docs/specs/TECHNICAL-SPEC.md](docs/specs/TECHNICAL-SPEC.md) — architecture, bundled library versions, contracts, and performance design
- [docs/architecture/SYSTEM-ARCHITECTURE.md](docs/architecture/SYSTEM-ARCHITECTURE.md) — Mermaid C4 and pipeline diagrams
- [docs/decisions/](docs/decisions/) — immutable MADR v4.0.0 architecture decision records
- [docs/plans/PLAN.md](docs/plans/PLAN.md) — active upstream stabilization and wave execution plan

## License

The application itself is licensed under the GNU General Public License v2. See [LICENSE](LICENSE) for details.

The bundled libheif, libde265, and LibRaw are LGPL-licensed, so they are shipped as DLLs rather than statically linked. Users are free to replace those DLLs.
