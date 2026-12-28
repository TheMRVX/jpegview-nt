---
status: accepted
date: 2026-12-28
---

# Use CodeQL Advanced Setup on `windows-2022` and Modernized CI Workflows

## Context and Problem Statement

`JPEGView-nt` is a Windows-only C++17/WTL/ATL application with Python helper scripts and GitHub Actions workflows. GitHub's CodeQL Default Setup runs `c-cpp` builds on Linux runners that cannot compile Win32/WTL headers, and legacy workflows inherited from `sylikc/jpegview` rely on retired `windows-2019` runners that stay queued indefinitely.

## Decision Drivers

- Real static analysis of the compiled Windows `Release|x64` C++17 binary (`JPEGView.sln`).
- Coverage of Python scripts (`extras/scripts/`) and GitHub Actions workflows.
- Fast, reliable PR checks with zero permanently queued legacy jobs.

## Considered Options

- CodeQL Advanced Setup (`.github/workflows/codeql.yml`) with manual `windows-2022` C++ build + `ubuntu-latest` for Python/Actions
- GitHub CodeQL Default Setup

## Decision Outcome

Chosen option: "CodeQL Advanced Setup (`.github/workflows/codeql.yml`) with manual `windows-2022` C++ build + `ubuntu-latest` for Python/Actions", because it compiles `src/JPEGView.sln` cleanly with WTL and MSBuild on `windows-2022` while keeping Python and Actions scans fast on Linux.

### Consequences

- Good, because `c-cpp`, `python`, and `actions` CodeQL checks execute and pass on PRs.
- Good, because `build-release-x64.yml` and `release.yml` share the exact same `windows-2022` + `wtl-submodule` + `build.bat` toolchain.
- Bad, because CodeQL Default Setup must remain disabled in GitHub repository settings to avoid conflicting uploads.

### Confirmation

Verified via `.github/workflows/codeql.yml`, `.github/workflows/build-release-x64.yml`, and `.github/workflows/docs-ci.yml` check runs on pull requests.

## Pros and Cons of the Options

### CodeQL Advanced Setup

- Good, because it supports custom Windows MSBuild flags and WTL submodule initialization.
- Bad, because the workflow YAML must be maintained in Git (mitigated by Dependabot `github-actions` updates).

### GitHub CodeQL Default Setup

- Good, because zero workflow YAML is required.
- Bad, because Linux autobuild fails on Win32/WTL/ATL C++17 code and conflicts with custom CodeQL workflows.
