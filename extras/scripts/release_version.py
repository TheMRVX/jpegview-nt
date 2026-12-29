"""SemVer tag validation, Win32 version injection, and release notes helper.

Single source of truth shared by .github/workflows/release.yml and local scripts.
Uses only the Python standard library.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import difflib
import hashlib
from pathlib import Path
import re
import sys

MAX_WIN32_WORD = 65535
MAX_CHANGELOG_CHARS = 60_000
SHA256_CHUNK_SIZE = 65_536

RESOURCE_H_REL = Path("src/JPEGView/resource.h")
JPEGVIEW_RC_REL = Path("src/JPEGView/JPEGView.rc")


@dataclass(frozen=True)
class SemVerInfo:
    tag: str
    version: str
    major: int
    minor: int
    patch: int
    prerelease: str
    win32_version: str
    win32_dotted: str
    is_prerelease: bool
    branch_name: str


def _is_ascii_alnum_or_hyphen(text: str) -> bool:
    for ch in text:
        code = ord(ch)
        is_digit = 48 <= code <= 57
        is_upper = 65 <= code <= 90
        is_lower = 97 <= code <= 122
        if not (is_digit or is_upper or is_lower or code == 45):
            return False
    return True


def _is_nonneg_int_no_leading_zero(part: str) -> bool:
    if not part or not part.isascii() or not part.isdigit():
        return False
    return part == "0" or not part.startswith("0")


def parse_semver(raw: str, require_v_prefix: bool) -> SemVerInfo:
    """Validate a strict SemVer string (without build metadata) for Win32 releases."""
    if not raw or raw != raw.strip():
        raise ValueError(f"Invalid version {raw!r}: empty or contains whitespace.")
    if "+" in raw:
        raise ValueError(
            f"Invalid version {raw!r}: SemVer build metadata ('+') is not supported."
        )

    if require_v_prefix:
        if not raw.startswith("v"):
            raise ValueError(
                f"Invalid tag {raw!r}: expected leading 'v' (e.g. v1.4.0 or v1.4.0-rc.1)."
            )
        version = raw[1:]
    else:
        version = raw[1:] if raw.startswith("v") else raw

    if not version or not version.isascii():
        raise ValueError(f"Invalid version {raw!r}: must be non-empty ASCII.")

    core, sep, prerelease = version.partition("-")
    core_parts = core.split(".")
    if len(core_parts) != 3:
        raise ValueError(
            f"Invalid version {raw!r}: expected MAJOR.MINOR.PATCH (e.g. 1.4.0)."
        )

    numbers: list[int] = []
    for label, part in zip(("MAJOR", "MINOR", "PATCH"), core_parts):
        if not _is_nonneg_int_no_leading_zero(part):
            raise ValueError(
                f"Invalid {label} component {part!r} in {raw!r}: "
                "must be a non-negative integer without leading zeros."
            )
        num = int(part)
        if num > MAX_WIN32_WORD:
            raise ValueError(
                f"Invalid {label} component {num} in {raw!r}: "
                f"exceeds Win32 VERSIONINFO limit ({MAX_WIN32_WORD})."
            )
        numbers.append(num)

    major, minor, patch = numbers
    if sep == "-":
        if not prerelease:
            raise ValueError(
                f"Invalid version {raw!r}: prerelease suffix after '-' cannot be empty."
            )
        for ident in prerelease.split("."):
            if not ident or not _is_ascii_alnum_or_hyphen(ident):
                raise ValueError(
                    f"Invalid prerelease identifier {ident!r} in {raw!r}: "
                    "only ASCII letters, digits, and '-' are allowed."
                )
            if ident.isdigit() and not _is_nonneg_int_no_leading_zero(ident):
                raise ValueError(
                    f"Invalid numeric prerelease identifier {ident!r} in {raw!r}: "
                    "leading zeros are not allowed."
                )
        is_prerelease = True
    else:
        is_prerelease = False

    normalized = f"{major}.{minor}.{patch}"
    if is_prerelease:
        normalized = f"{normalized}-{prerelease}"

    return SemVerInfo(
        tag=f"v{normalized}",
        version=normalized,
        major=major,
        minor=minor,
        patch=patch,
        prerelease=prerelease,
        win32_version=f"{major},{minor},{patch},0",
        win32_dotted=f"{major}.{minor}.{patch}.0",
        is_prerelease=is_prerelease,
        branch_name=f"chore/sync-version-{normalized}",
    )


def _replace_exactly_once(
    text: str, pattern: str, replacement: str, label: str, path: Path
) -> str:
    compiled = re.compile(pattern, re.MULTILINE)
    updated, count = compiled.subn(lambda _match: replacement, text)
    if count != 1:
        raise ValueError(
            f"Expected exactly 1 match for {label} in {path}, found {count}."
        )
    return updated


def _replace_prefix_exactly_once(
    text: str, pattern: str, suffix: str, label: str, path: Path
) -> str:
    compiled = re.compile(pattern, re.MULTILINE)
    updated, count = compiled.subn(lambda match: f"{match.group(1)}{suffix}", text)
    if count != 1:
        raise ValueError(
            f"Expected exactly 1 match for {label} in {path}, found {count}."
        )
    return updated


def _has_bare_lf(text: str) -> bool:
    return text.count("\n") != text.count("\r\n")


def _unified_diff(path: Path, before: str, after: str) -> str:
    lines = difflib.unified_diff(
        before.splitlines(),
        after.splitlines(),
        fromfile=f"a/{path.as_posix()}",
        tofile=f"b/{path.as_posix()}",
        lineterm="",
    )
    return "\n".join(lines)


def _compute_updated_sources(
    info: SemVerInfo, repo_root: Path
) -> list[tuple[Path, str, str]]:
    resource_h = repo_root / RESOURCE_H_REL
    jpegview_rc = repo_root / JPEGVIEW_RC_REL

    res_before = resource_h.read_bytes().decode("latin1")
    res_after = _replace_exactly_once(
        res_before,
        r'^#define JPEGVIEW_VERSION "[^"\r\n]*"(?=\r?$)',
        f'#define JPEGVIEW_VERSION "{info.version}\\0"',
        "JPEGVIEW_VERSION",
        RESOURCE_H_REL,
    )
    if not _has_bare_lf(res_before) and _has_bare_lf(res_after):
        raise ValueError(f"Line-ending corruption detected in {RESOURCE_H_REL}.")

    rc_before = jpegview_rc.read_bytes().decode("latin1")
    rc_after = _replace_prefix_exactly_once(
        rc_before,
        r"^( FILEVERSION )\d+,\d+,\d+,\d+(?=\r?$)",
        info.win32_version,
        "FILEVERSION",
        JPEGVIEW_RC_REL,
    )
    rc_after = _replace_prefix_exactly_once(
        rc_after,
        r"^( PRODUCTVERSION )\d+,\d+,\d+,\d+(?=\r?$)",
        info.win32_version,
        "PRODUCTVERSION",
        JPEGVIEW_RC_REL,
    )
    rc_after = _replace_prefix_exactly_once(
        rc_after,
        r'^(\s*VALUE "FileVersion", )"[^"\r\n]*"(?=\r?$)',
        f'"{info.version}"',
        'VALUE "FileVersion"',
        JPEGVIEW_RC_REL,
    )
    rc_after = _replace_prefix_exactly_once(
        rc_after,
        r'^(\s*VALUE "ProductVersion", )"[^"\r\n]*"(?=\r?$)',
        f'"{info.version}"',
        'VALUE "ProductVersion"',
        JPEGVIEW_RC_REL,
    )
    if not _has_bare_lf(rc_before) and _has_bare_lf(rc_after):
        raise ValueError(f"Line-ending corruption detected in {JPEGVIEW_RC_REL}.")

    return [
        (RESOURCE_H_REL, res_before, res_after),
        (JPEGVIEW_RC_REL, rc_before, rc_after),
    ]


def _extract_changelog_section(changelog_path: Path, version: str) -> str:
    if not changelog_path.is_file():
        return ""

    raw_text = changelog_path.read_bytes().decode("latin1")
    lines = raw_text.splitlines()
    target_lower = version.lower()

    sections: dict[str, list[str]] = {}
    current_key: str | None = None
    current_lines: list[str] = []

    for line in lines:
        if line.startswith("[") and "]" in line:
            if current_key is not None:
                sections[current_key] = current_lines
            label = line[1 : line.index("]")].strip().lower()
            if label.startswith("v") and len(label) > 1 and label[1].isdigit():
                label = label[1:]
            current_key = label
            current_lines = []
        elif current_key is not None:
            current_lines.append(line)

    if current_key is not None:
        sections[current_key] = current_lines

    selected = sections.get(target_lower)
    if selected is None:
        selected = sections.get("unreleased", [])

    while selected and not selected[0].strip():
        selected = selected[1:]
    while selected and not selected[-1].strip():
        selected = selected[:-1]

    body = "\n".join(selected)
    if len(body) > MAX_CHANGELOG_CHARS:
        body = body[:MAX_CHANGELOG_CHARS].rstrip() + "\n...(truncated)"
    return body


def _sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as fh:
        while True:
            chunk = fh.read(SHA256_CHUNK_SIZE)
            if not chunk:
                break
            digest.update(chunk)
    return digest.hexdigest()


def cmd_parse(args: argparse.Namespace) -> int:
    info = parse_semver(args.tag, require_v_prefix=True)
    fields = [
        ("tag", info.tag),
        ("version", info.version),
        ("major", str(info.major)),
        ("minor", str(info.minor)),
        ("patch", str(info.patch)),
        ("win32_version", info.win32_version),
        ("win32_dotted", info.win32_dotted),
        ("is_prerelease", "true" if info.is_prerelease else "false"),
        ("branch_name", info.branch_name),
    ]
    payload = "".join(f"{key}={value}\n" for key, value in fields)
    sys.stdout.write(payload)

    if args.github_output:
        out_path = Path(args.github_output)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        with out_path.open("a", encoding="utf-8", newline="\n") as fh:
            fh.write(payload)
    return 0


def cmd_apply(args: argparse.Namespace) -> int:
    info = parse_semver(args.version, require_v_prefix=False)
    repo_root = Path(args.repo_root)
    updates = _compute_updated_sources(info, repo_root)

    changed: list[tuple[Path, str, str]] = [
        (rel, before, after) for rel, before, after in updates if before != after
    ]

    if args.dry_run:
        if not changed:
            print(f"Already up to date for {info.tag}.")
            return 0
        for rel, before, after in changed:
            print(_unified_diff(rel, before, after))
        return 0

    if args.check:
        if not changed:
            print(f"Version metadata matches {info.tag}.")
            return 0
        for rel, before, after in changed:
            print(_unified_diff(rel, before, after))
        return 1

    if not changed:
        print(f"No changes needed; source version metadata already at {info.tag}.")
        return 0

    for rel, _before, after in changed:
        target = repo_root / rel
        target.write_bytes(after.encode("latin1"))
        print(f"Updated {rel.as_posix()} to {info.version} ({info.win32_dotted}).")
    return 0


def cmd_notes(args: argparse.Namespace) -> int:
    info = parse_semver(args.version, require_v_prefix=False)
    zip_path = Path(args.zip)
    if not zip_path.is_file():
        raise FileNotFoundError(f"ZIP file not found: {zip_path}")

    digest = _sha256_file(zip_path)
    checksum_line = f"{digest} *{zip_path.name}"

    sha_path = Path(args.sha256)
    sha_path.parent.mkdir(parents=True, exist_ok=True)
    sha_path.write_text(f"{checksum_line}\n", encoding="utf-8", newline="\n")

    changelog_body = _extract_changelog_section(Path(args.changelog), info.version)

    github_notes = ""
    if args.github_notes:
        gh_path = Path(args.github_notes)
        if gh_path.is_file():
            github_notes = gh_path.read_text(encoding="utf-8", errors="replace").strip()

    parts: list[str] = []
    if changelog_body:
        parts.append("## Highlights (from CHANGELOG.txt)\n\n" + changelog_body)

    parts.append(f"## Checksums\n\n```text\n{checksum_line}\n```")

    if github_notes:
        parts.append(github_notes)

    markdown = "\n\n".join(parts) + "\n"

    if args.output:
        out_path = Path(args.output)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(markdown, encoding="utf-8", newline="\n")
    else:
        sys.stdout.write(markdown)
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="SemVer tag validation, Win32 version injection, and release notes helper."
    )
    sub = parser.add_subparsers(dest="command", required=True)

    p_parse = sub.add_parser("parse", help="Validate a vMAJOR.MINOR.PATCH tag.")
    p_parse.add_argument("tag", help="Git tag (must start with 'v').")
    p_parse.add_argument(
        "--github-output",
        help="Optional path to append key=value lines for GitHub Actions.",
    )
    p_parse.set_defaults(func=cmd_parse)

    p_apply = sub.add_parser(
        "apply", help="Inject version metadata into resource.h and JPEGView.rc."
    )
    p_apply.add_argument("version", help="SemVer tag or version string.")
    p_apply.add_argument(
        "--repo-root", default=".", help="Repository root path (default: current dir)."
    )
    mode = p_apply.add_mutually_exclusive_group()
    mode.add_argument(
        "--check",
        action="store_true",
        help="Exit non-zero if version metadata does not match.",
    )
    mode.add_argument(
        "--dry-run",
        action="store_true",
        help="Print planned unified diff without writing files.",
    )
    p_apply.set_defaults(func=cmd_apply)

    p_notes = sub.add_parser(
        "notes", help="Write SHA-256 checksum file and compose hybrid release notes."
    )
    p_notes.add_argument("version", help="SemVer tag or version string.")
    p_notes.add_argument("--zip", required=True, help="Path to packaged release ZIP.")
    p_notes.add_argument("--sha256", required=True, help="Output path for .sha256 file.")
    p_notes.add_argument(
        "--changelog",
        default="CHANGELOG.txt",
        help="Path to CHANGELOG.txt (default: CHANGELOG.txt).",
    )
    p_notes.add_argument(
        "--github-notes",
        help="Optional file containing GitHub auto-generated release notes.",
    )
    p_notes.add_argument(
        "--output",
        help="Optional output path for release notes markdown (default: stdout).",
    )
    p_notes.set_defaults(func=cmd_notes)

    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
