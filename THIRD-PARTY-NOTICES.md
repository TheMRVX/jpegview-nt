# Third-Party Notices

JPEGView-nt itself is licensed under the GNU General Public License, version 2
or (at your option) any later version — see [NOTICE](NOTICE) for copyright
attribution and [LICENSE](LICENSE) ([COPYING.txt](COPYING.txt)) for the full
text.

The release build also contains the third-party components listed below. Each
one keeps its own license; the full, unmodified license text of every component
is in the [licenses/](licenses/) folder.

## Components

| Component | Version | Used for | Linked as | License | License file(s) |
| --- | --- | --- | --- | --- | --- |
| [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) | 3.2.0 | JPEG | static | IJG, BSD-3-Clause, zlib | `libjpeg-turbo.LICENSE.txt`, `libjpeg-turbo.README.ijg` |
| [libpng](https://github.com/glennrp/libpng) (+ APNG patch) | 1.6.40 | PNG, APNG | static | libpng License v2 | `libpng.LICENSE` |
| [zlib](https://github.com/madler/zlib) | 1.3 | PNG, SVGZ | static | zlib | `zlib.LICENSE` |
| [libwebp](https://github.com/webmproject/libwebp) | 1.6.0 | WebP | static | BSD-3-Clause + patent grant | `libwebp.COPYING`, `libwebp.PATENTS` |
| [libjxl](https://github.com/libjxl/libjxl) | 0.12.0 | JPEG XL | DLL | BSD-3-Clause + patent grant | `libjxl.LICENSE`, `libjxl.PATENTS` |
| [Brotli](https://github.com/google/brotli) | 1.2.1 | JPEG XL | DLL | MIT | `brotli.LICENSE` |
| [libheif](https://github.com/strukturag/libheif) | 1.23.7 | HEIF/HEIC | DLL | LGPL-3.0 | `libheif.COPYING` |
| [libde265](https://github.com/strukturag/libde265) | 1.1.3 | HEIF/HEIC | DLL | LGPL-3.0 | `libde265.COPYING` |
| [libavif](https://github.com/AOMediaCodec/libavif) | 1.4.2 | AVIF | DLL | BSD-2-Clause | `libavif.LICENSE` |
| [dav1d](https://code.videolan.org/videolan/dav1d) | 1.5.4 | AVIF | DLL | BSD-2-Clause | `dav1d.COPYING` |
| [LibRaw](https://github.com/LibRaw/LibRaw) | 0.22.3 | Camera RAW | DLL | LGPL-2.1 or CDDL-1.0 | `LibRaw.COPYRIGHT`, `LibRaw.LICENSE.LGPL`, `LibRaw.LICENSE.CDDL` |
| [Little CMS](https://github.com/mm2/Little-CMS) | 2.19.1 | Color management | DLL | MIT | `lcms2.LICENSE` |
| [lunasvg](https://github.com/sammycage/lunasvg) | 3.5.0 | SVG | static | MIT | `lunasvg.LICENSE` |
| [plutovg](https://github.com/sammycage/plutovg) | (bundled with lunasvg) | SVG | static | MIT | `plutovg.LICENSE` |
| [QOI](https://github.com/phoboslab/qoi) | — | QOI | compiled in | MIT | `qoi.LICENSE` |
| [mimalloc](https://github.com/microsoft/mimalloc) | — | Memory allocator | static | MIT | `mimalloc.LICENSE` |
| [WTL](https://sourceforge.net/projects/wtl/) | 10.0 | UI framework (headers) | compiled in | MS-PL | `WTL.MS-PL.txt` |

This software is based in part on the work of the Independent JPEG Group.

The Microsoft Visual C++ runtime DLLs (`msvcp140.dll`, `vcruntime140.dll`,
`vcruntime140_1.dll`) are redistributed under the Visual Studio
redistributable terms and are not covered by the GPL.

## LGPL components

libheif, libde265 and LibRaw are shipped as separate, unmodified DLLs that
JPEGView-nt loads at run time. You may replace them with your own compatible
builds.

Their corresponding source code is available from the upstream projects at the
exact versions listed above. The same commits are pinned as git submodules
under [extras/third_party/](extras/third_party/), and the scripts used to build
them are in [extras/scripts/](extras/scripts/).
