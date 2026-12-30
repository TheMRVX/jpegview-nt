# Security Policy

JPEGView-nt decodes untrusted image files, metadata blocks (EXIF/XMP/ICC), and
vector graphics in native C++17 alongside bundled third-party codec libraries on
Windows x64. Treat image parsers, SIMD/thread-pool pipelines, WIC interop, and
bundled codec DLLs as security-sensitive components.

## Supported Versions

Security fixes are prioritized for the latest published release (`v1.4.x`) and
the current `main` branch. Earlier releases and upstream forks
(`aviscaerulea/jpegview-nt` and `sylikc/jpegview`) are not supported by this
repository. See [Releases](https://github.com/TheMRVX/jpegview-nt/releases) for
the latest available build.

| Version | Supported |
| --- | --- |
| Latest release (`v1.4.x`) / `main` | Yes |
| Earlier releases | No |

## Reporting a Vulnerability

**Do not publish exploit details, weaponized image files, or unpatched
vulnerabilities in public GitHub issues, pull requests, or discussions.**

Use GitHub's
[private vulnerability reporting](https://github.com/TheMRVX/jpegview-nt/security/advisories/new)
form, which is enabled for this repository. Reports submitted there remain
private to project maintainers and people explicitly added to the advisory. If
the form is unavailable, check the repository
[Security tab](https://github.com/TheMRVX/jpegview-nt/security) or contact the
maintainer privately using contact information published on their
[GitHub profile](https://github.com/TheMRVX). Do not post exploit details
publicly while a private channel is being arranged.

In your private report, please include:

- JPEGView-nt version or commit SHA and Windows edition/build (`x64`).
- Affected image format, decoder, or feature (for example, SVG, APNG, DDS,
  EXIF, ICC, or `/converttojpeg`).
- Minimal reproduction steps and a sanitized sample file (strip personal EXIF,
  GPS, or private content whenever possible).
- Observed impact (crash, out-of-bounds read/write, hang, NTLM leak, or
  information disclosure) and any crash trace or AddressSanitizer/debugger notes.
- Potential root cause or mitigation, if known.

JPEGView-nt is a small, community-maintained project; there is no published
guaranteed response-time SLA or bug-bounty program. Please allow maintainers
reasonable time to triage, reproduce, and coordinate a fix before public
disclosure.

## Security Hardening and Assumptions

- **Pixel and dimension ceilings ([ADR-0002](docs/decisions/0002-x64-avx2-500m-pixel-cap-and-bundled-library-constraints.md)):**
  On x64, `MAX_IMAGE_PIXELS` is capped at 500M pixels (`src/JPEGView/MaxImageDef.h`)
  and `MAX_IMAGE_DIMENSION` at `65535` to prevent 32-bit `stride * height`
  integer wraparound across decoders and DIB allocations. SVG input size is
  capped at 50 MB on x64.
- **SVG external/embedded image blocking:** SVG `<image>` tags are neutralized
  prior to `lunasvg` parsing to prevent external/UNC/SMB NTLM leaks and bundled
  image-loader attack surface.
- **Legacy `dcraw` disabled on x64:** Camera RAW decoding uses bundled
  `LibRaw` (with TALOS and CVE hardening) rather than legacy `dcraw`.
- **Bundled third-party codec libraries:** JPEGView-nt ships pinned third-party
  codec binaries (listed in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) and
  [docs/specs/TECHNICAL-SPEC.md](docs/specs/TECHNICAL-SPEC.md)), including
  explicit security pins such as `brotli v1.2.1` (CVE-2026-111497) when
  rebuilding `libjxl`. Vulnerabilities originating inside upstream codec
  libraries may require coordinated upstream reporting and a Windows DLL rebuild.
- **Unsigned binaries:** Release executables and DLLs are not Authenticode
  code-signed, so Windows SmartScreen may warn on first launch. Verify downloads
  against the `.sha256` checksum files published with each GitHub Release.
- **Portable storage:** By default (`StoreToEXEPath=true`), settings are written
  beside `JPEGView.exe`. Extract to a user-writable directory rather than
  `Program Files`, or set `StoreToEXEPath=false` to store settings under
  `%AppData%`.
- **Automated scanning:** Pull requests and `main` are checked by GitHub
  CodeQL (`c-cpp` on `windows-2022`, `python` and `actions` on `ubuntu-latest`),
  Gitleaks secret scanning, and weekly Dependabot updates for GitHub Actions.

For security-sensitive code contributions, review
[CONTRIBUTING.md](CONTRIBUTING.md#security-sensitive-and-critical-module-changes)
and [.agents/rules/critical-modules.md](.agents/rules/critical-modules.md).
