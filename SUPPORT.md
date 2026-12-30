# Support and Questions

JPEGView-nt is a community-maintained Windows image viewer forked from
`aviscaerulea/jpegview-nt` and `sylikc/jpegview`. There is no guaranteed
response time, paid support agreement, or published direct support email.

## Where to Go

- **Usage questions, configuration help, and general discussion:** Start a
  thread in [GitHub Discussions](https://github.com/TheMRVX/jpegview-nt/discussions)
  after checking [README.md](README.md) and the inline comments in
  `JPEGView.ini`.
- **Reproducible bugs and crashes:** Search
  [existing issues](https://github.com/TheMRVX/jpegview-nt/issues) first, then
  open a report using the
  [issue chooser](https://github.com/TheMRVX/jpegview-nt/issues/new/choose).
- **Feature requests and format support proposals:** Open a feature request
  issue describing your use case and expected behavior.
- **UI translation corrections:** Open a translation issue via the
  [issue chooser](https://github.com/TheMRVX/jpegview-nt/issues/new/choose) or
  submit a pull request targeting `src/JPEGView/Config/language/`.
- **Building from source and architecture:** See
  [CONTRIBUTING.md](CONTRIBUTING.md) and
  [docs/specs/TECHNICAL-SPEC.md](docs/specs/TECHNICAL-SPEC.md).
- **Security vulnerabilities:** Follow [SECURITY.md](SECURITY.md) — never
  report security issues in public discussions or issues.

## What to Include When Asking for Help

- JPEGView-nt release version (or commit SHA) from `About` or the release ZIP
  filename.
- Windows edition and build (64-bit Windows 10 or 11).
- Image format, approximate resolution, and whether the issue happens on one
  file or all files.
- Relevant `JPEGView.ini` or `KeyMap.txt` customizations and exact steps to
  reproduce.
- If attaching a sample image, strip personal EXIF/GPS metadata and avoid
  uploading private or sensitive images.

## Scope Notes

- This repository builds **64-bit Windows 10/11 (`x64`)** portable ZIPs only
  (no 32-bit/XP build and no MSI installer).
- The Scoop package (`aviscaerulea/scoop-bucket`) installs `aviscaerulea`'s
  build rather than this fork; please report issues with that package to its
  upstream repository.
- Release binaries are currently unsigned, so Windows SmartScreen warnings on
  first run are expected; verify downloads using the `.sha256` checksum files
  published alongside each release.
