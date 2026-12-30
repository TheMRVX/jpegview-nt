## Summary

What problem does this change solve and how?

## Related issue

Closes #

## Changes

-

## Validation

- [ ] Checked the complete diff for unrelated files, build artifacts, and secrets
- [ ] Verified a clean `Release|x64` build via `src\JPEGView.sln` (locally on Windows or in GitHub Actions)
- [ ] Manually tested affected image formats, CLI modes, or UI flows (note details below)
- [ ] Preserved CRLF line endings on Win32 C++/INI/`CHANGELOG.txt` files and `JPEGView.ini` / `JPEGView.ini.tpl` parity (if applicable)
- [ ] Updated relevant documentation (`README.md`, `docs/specs/`, or `CHANGELOG.txt` in pure ASCII) and verified links / Markdown lint

**Commands run and manual verification notes:**

## Risk, security, and ADR compliance

Note any implications for:

- Untrusted-image parsers, EXIF/ICC readers, SIMD (SSE2 baseline + runtime AVX2 dispatch per ADR-0005), thread pools, or `WICLoader`
- Safety invariants in ADR-0002 (500M px x64 cap, SVG `<image>` blocking, `dcraw` disabled on x64, pinned codec libraries)
- Untested Windows versions or hardware configurations

## Reviewer notes

List trade-offs, screenshots for UI changes, or remaining concerns, if relevant.
