# JPEGView-nt

[![Release](https://img.shields.io/github/v/release/TheMRVX/jpegview-nt)](https://github.com/TheMRVX/jpegview-nt/releases/latest)
[![License](https://img.shields.io/github/license/TheMRVX/jpegview-nt)](LICENSE)
[![Build](https://github.com/TheMRVX/jpegview-nt/actions/workflows/build-release-x64.yml/badge.svg)](https://github.com/TheMRVX/jpegview-nt/actions/workflows/build-release-x64.yml)

A small, fast image viewer for Windows. No installer, no background services —
unzip it and open a picture.

This is my fork of [aviscaerulea/jpegview-nt](https://github.com/aviscaerulea/jpegview-nt),
which in turn builds on [sylikc/jpegview](https://github.com/sylikc/jpegview)
(`v1.3.46.0`, commit `efd55a1`). Compared to sylikc's version it opens more
formats (SVG, newer HEIC/AVIF/JPEG XL decoders), uses runtime AVX2 SIMD and more CPU cores,
and fixes a number of crashes and hangs. See [CHANGELOG.txt](CHANGELOG.txt) for
the details.

## What it opens

| Kind | Formats |
| --- | --- |
| Everyday | JPEG, PNG/APNG, GIF, BMP, TIFF |
| Newer | WebP, AVIF, HEIC/HEIF/HIF, JPEG XL, QOI |
| Vector | SVG, SVGZ |
| Other | TGA, PSD/PSB, DDS, ICO, WMF, EMF |
| Camera RAW | DNG, CR2, CR3, NEF, ARW, ORF, RW2, RAF and [whatever LibRaw supports](https://www.libraw.org/supported-cameras) |
| Through WIC | JXR, WDP, HDP |

Anything Windows itself can decode (via WIC) will usually open too.

Besides viewing, you can tweak sharpness, contrast, color balance, rotation and
perspective on the fly, run a slideshow over a folder, and switch the UI between
30 languages (it picks your Windows language by default).

## Download

You need 64-bit Windows 10 or 11 (any x64 CPU with SSE2; AVX2 is used automatically when supported).

1. Grab the ZIP from the [latest release](https://github.com/TheMRVX/jpegview-nt/releases/latest).
2. Extract it somewhere you can write to.
3. Run `JPEGView.exe`.

Settings are saved next to the exe, so don't put it under `Program Files`.

There is also a Scoop package, but it installs **aviscaerulea's** build, not
this fork:

```shell
scoop bucket add aviscaerulea https://github.com/aviscaerulea/scoop-bucket
scoop install jpegview-nt
```

## Using it

Drop an image on `JPEGView.exe` or use "Open with" in Explorer. Once it's open
you can step through the rest of the folder.

| Key | What it does |
| --- | --- |
| ← / → or mouse wheel | Previous / next image |
| Space | Fit to screen ↔ 100% |
| Ctrl + ↑ / ↓ | Zoom in / out |
| F11 | Full screen |
| Ctrl + N | Show the navigation panel |
| Ctrl + C | Copy image |
| Ctrl + S | Save |

Cropping, rotation and perspective correction live in the navigation panel at
the bottom of the window.

### Command-line conversion

Convert HEIC/HEIF/HIF, WebP, or other non-JPEG images straight to JPEG without
opening the viewer window:

```bat
JPEGView.exe /converttojpeg [/quiet] "photo 1.heic" "photo 2.webp"
```

Outputs are saved beside each source file with a numbered suffix if a target
`.jpg` already exists, normalized to upright orientation and standard sRGB, and
respect `JPEGSaveQuality` in `JPEGView.ini`. Use `/quiet` (or `/silent`) to
suppress error dialogs in scripts; exit code is `0` when all files succeed.

## Settings

Everything is in `JPEGView.ini`, and each option is commented in the file
itself. The ones you're most likely to touch:

| Key | Default | Notes |
| --- | --- | --- |
| `StoreToEXEPath` | `true` | `false` saves settings to `%AppData%` instead |
| `CPUCoresUsed` | `0` | `0` = use all logical cores, or set `1`–`64` |
| `ReadAheadBuffers` | `5` | `2`–`8`; more = faster browsing, more RAM |
| `Language` | `auto` | Follows Windows unless set |

To change key bindings, copy `KeyMap.txt.default` to `KeyMap.txt` and edit
that.

## Known limitations

- x64 only. No 32-bit build, no MSI.
- The exe isn't signed, so SmartScreen will complain the first time.
- Images embedded inside SVG files are deliberately not loaded.
- The help files in `doc/` come from upstream and don't mention fork-specific
  changes.

## Building and contributing

Build with Visual Studio 2022 (or 2026) on Windows:

```bat
build.bat src\JPEGView.sln Release x64
```

Always build the solution, not the `.vcxproj` on its own. See
[CONTRIBUTING.md](CONTRIBUTING.md) for development setup and PR guidelines,
[CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md) for community standards,
[SECURITY.md](SECURITY.md) for reporting vulnerabilities, and
[SUPPORT.md](SUPPORT.md) for help. Repository governance rules live in
[AGENTS.md](AGENTS.md); design notes and decisions are under [docs/](docs/)
(start with the [technical spec](docs/specs/TECHNICAL-SPEC.md) and the
[ADRs](docs/decisions/)).

## License

GPL v2 or later — see [NOTICE](NOTICE) for copyright attribution and
[LICENSE](LICENSE) (also in [COPYING.txt](COPYING.txt)) for the full text.

Bundled libraries keep their own licenses; they're listed in
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) with full texts in
[licenses/](licenses/). libheif, libde265 and LibRaw are LGPL, so they ship as
separate DLLs that you can swap out for your own builds.
