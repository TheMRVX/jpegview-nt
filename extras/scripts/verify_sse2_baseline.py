"""Verify universal x64 SSE2 baseline and isolated per-file AVX2 codegen (ADR-0005).

Checks:
1. MSBuild XML policy:
   - WICLoader.vcxproj contains no AdvancedVectorExtensions setting.
   - JPEGView.vcxproj contains no AdvancedVectorExtensions setting in any
     ItemDefinitionGroup, while keeping per-file AdvancedVectorExtensions2 on
     ApplyFilterAVX.cpp for Release|x64.
2. Optional COFF .obj machine-code scan (--obj-dir):
   - Verifies every *.obj is a native AMD64 COFF object (Machine == 0x8664).
   - Verifies ApplyFilterAVX.obj exists and emits vzeroupper (C5 F8 77) >= 1.
   - Scans executable sections of every other .obj for common VEX/AVX opcodes
     (vzeroupper, vpxor xmm0, RIP-relative vmovdqu/vmovups stores).
   - Allows non-CRT sections ONLY when that section's COFF relocations directly
     reference an MSVC runtime CPUID dispatch flag (__isa_available or
     _Avx2WmemEnabled, e.g. inline CRT wmemchr/wmemcmp helpers). Fails on any
     unguarded VEX opcode or any VEX opcode in CRT dynamic initializers
     (.CRT* / ??__E*).
"""

from __future__ import annotations

import argparse
from pathlib import Path
import struct
import sys
import xml.etree.ElementTree as ET

COFF_MACHINE_AMD64 = 0x8664
COFF_HEADER_SIZE = 20
SECTION_HEADER_SIZE = 40
SYMBOL_RECORD_SIZE = 18
RELOC_RECORD_SIZE = 10
IMAGE_SCN_MEM_EXECUTE = 0x20000000
IMAGE_SCN_LNK_NRELOC_OVFL = 0x01000000
IMAGE_SYM_CLASS_EXTERNAL = 2
IMAGE_SYM_CLASS_STATIC = 3

RUNTIME_DISPATCH_GUARDS: tuple[str, ...] = (
    "__isa_available",
    "_Avx2WmemEnabled",
)

PATTERNS: tuple[tuple[str, bytes], ...] = (
    ("vzeroupper", b"\xC5\xF8\x77"),
    ("vpxor_xmm0", b"\xC5\xF9\xEF\xC0"),
    ("vmovdqu_rip", b"\xC5\xFA\x7F\x05"),
    ("vmovups_rip", b"\xC5\xF8\x11\x05"),
)


def _local_name(tag: str) -> str:
    if "}" in tag:
        return tag.split("}", 1)[1]
    return tag


def check_vcxproj_policies(repo_root: Path) -> None:
    wic_path = repo_root / "src/WICLoader/WICLoader.vcxproj"
    jpg_path = repo_root / "src/JPEGView/JPEGView.vcxproj"

    # Check WICLoader.vcxproj
    wic_root = ET.parse(wic_path).getroot()
    for elem in wic_root.iter():
        if _local_name(elem.tag) == "EnableEnhancedInstructionSet":
            val = (elem.text or "").strip()
            if "AdvancedVectorExtensions" in val:
                raise ValueError(
                    f"{wic_path}: forbidden AVX instruction set setting '{val}'."
                )

    # Check JPEGView.vcxproj
    jpg_root = ET.parse(jpg_path).getroot()
    for child in jpg_root:
        if _local_name(child.tag) == "ItemDefinitionGroup":
            cond = child.attrib.get("Condition", "")
            for elem in child.iter():
                if _local_name(elem.tag) == "EnableEnhancedInstructionSet":
                    val = (elem.text or "").strip()
                    if "AdvancedVectorExtensions" in val:
                        raise ValueError(
                            f"{jpg_path}: forbidden global AVX setting '{val}' "
                            f"in ItemDefinitionGroup ({cond})."
                        )

    found_apply_filter_avx2_release = False
    for elem in jpg_root.iter():
        if _local_name(elem.tag) == "ClCompile":
            inc = elem.attrib.get("Include", "")
            if inc == "ApplyFilterAVX.cpp":
                for sub in elem:
                    if _local_name(sub.tag) == "EnableEnhancedInstructionSet":
                        cond = sub.attrib.get("Condition", "")
                        val = (sub.text or "").strip()
                        if "Release|x64" in cond and val == "AdvancedVectorExtensions2":
                            found_apply_filter_avx2_release = True
            else:
                for sub in elem:
                    if _local_name(sub.tag) == "EnableEnhancedInstructionSet":
                        val = (sub.text or "").strip()
                        if "AdvancedVectorExtensions" in val:
                            raise ValueError(
                                f"{jpg_path}: unexpected per-file AVX setting '{val}' on {inc}."
                            )

    if not found_apply_filter_avx2_release:
        raise ValueError(
            f"{jpg_path}: missing per-file AdvancedVectorExtensions2 on "
            "ApplyFilterAVX.cpp for Release|x64."
        )

    print(
        "PASS: MSBuild XML policy OK "
        "(SSE2 baseline global, per-file AVX2 isolated to ApplyFilterAVX.cpp)."
    )


def _read_cstr(data: bytes, offset: int) -> str:
    if offset < 0 or offset >= len(data):
        return ""
    end = data.find(b"\x00", offset)
    if end == -1:
        end = len(data)
    return data[offset:end].decode("ascii", errors="replace")


def _resolve_symbol_name(raw_name: bytes, data: bytes, str_tbl_offset: int) -> str:
    if raw_name[:4] == b"\x00\x00\x00\x00":
        str_off = struct.unpack_from("<I", raw_name, 4)[0]
        return _read_cstr(data, str_tbl_offset + str_off)
    return raw_name.rstrip(b"\x00").decode("ascii", errors="replace")


def _resolve_section_name(raw_name: bytes, data: bytes, str_tbl_offset: int) -> str:
    text = raw_name.rstrip(b"\x00").decode("ascii", errors="replace")
    if text.startswith("/") and text[1:].isdigit() and str_tbl_offset > 0:
        return _read_cstr(data, str_tbl_offset + int(text[1:]))
    return text


def _parse_symbols(
    data: bytes, sym_ptr: int, num_syms: int, obj_path: Path
) -> tuple[dict[int, str], dict[int, str], int]:
    """Return (sym_by_index, primary_func_by_section, str_tbl_offset)."""
    if sym_ptr == 0 or num_syms == 0:
        return {}, {}, 0

    str_tbl_offset = sym_ptr + num_syms * SYMBOL_RECORD_SIZE
    if str_tbl_offset > len(data):
        raise ValueError(f"{obj_path}: truncated COFF symbol table.")

    sym_by_index: dict[int, str] = {}
    primary_by_section: dict[int, str] = {}

    idx = 0
    while idx < num_syms:
        rec_off = sym_ptr + idx * SYMBOL_RECORD_SIZE
        raw_name, value, sec_num, _sym_type, storage_class, aux_count = struct.unpack_from(
            "<8sIhHBB", data, rec_off
        )
        name = _resolve_symbol_name(raw_name, data, str_tbl_offset)
        sym_by_index[idx] = name

        if (
            sec_num > 0
            and value == 0
            and storage_class in (IMAGE_SYM_CLASS_EXTERNAL, IMAGE_SYM_CLASS_STATIC)
            and name
            and not name.startswith(".")
            and sec_num not in primary_by_section
        ):
            primary_by_section[sec_num] = name

        idx += 1 + aux_count

    return sym_by_index, primary_by_section, str_tbl_offset


def _parse_reloc_symbols(
    data: bytes,
    reloc_ptr: int,
    num_relocs: int,
    characteristics: int,
    sym_by_index: dict[int, str],
    obj_path: Path,
) -> list[str]:
    if reloc_ptr == 0 or num_relocs == 0:
        return []

    start_idx = 0
    total_entries = num_relocs
    if (characteristics & IMAGE_SCN_LNK_NRELOC_OVFL) != 0 and num_relocs == 0xFFFF:
        if reloc_ptr + RELOC_RECORD_SIZE > len(data):
            raise ValueError(f"{obj_path}: truncated COFF overflow relocation header.")
        real_count, _sym_idx, _reloc_type = struct.unpack_from("<IIH", data, reloc_ptr)
        total_entries = real_count
        start_idx = 1

    if reloc_ptr + total_entries * RELOC_RECORD_SIZE > len(data):
        raise ValueError(f"{obj_path}: truncated COFF relocation table.")

    seen: set[str] = set()
    names: list[str] = []
    for r in range(start_idx, total_entries):
        _vaddr, sym_idx, _reloc_type = struct.unpack_from(
            "<IIH", data, reloc_ptr + r * RELOC_RECORD_SIZE
        )
        sym_name = sym_by_index.get(sym_idx, "")
        if sym_name and sym_name not in seen:
            seen.add(sym_name)
            names.append(sym_name)
    return names


def scan_coff_obj(
    obj_path: Path, is_avx_obj: bool
) -> tuple[dict[str, int], list[str], list[str]]:
    """Scan executable sections of an AMD64 COFF .obj.

    Returns (total_pattern_counts, allowed_notes, violation_messages).
    """
    data = obj_path.read_bytes()
    if len(data) < COFF_HEADER_SIZE:
        raise ValueError(f"{obj_path}: file too small ({len(data)} bytes) for COFF header.")

    machine, num_sections, _ts, sym_ptr, num_syms, opt_hdr_size, _chars = struct.unpack_from(
        "<HHIIIHH", data, 0
    )
    if machine == 0x0000:
        raise ValueError(
            f"{obj_path}: anonymous/LTCG object (Machine=0x0000); "
            "native AMD64 COFF output is required for verification."
        )
    if machine != COFF_MACHINE_AMD64:
        raise ValueError(
            f"{obj_path}: unexpected COFF Machine 0x{machine:04X} (expected 0x8664)."
        )

    sec_table_offset = COFF_HEADER_SIZE + opt_hdr_size
    sec_table_end = sec_table_offset + num_sections * SECTION_HEADER_SIZE
    if sec_table_end > len(data):
        raise ValueError(f"{obj_path}: truncated COFF section table.")

    sym_by_index, primary_by_section, str_tbl_offset = _parse_symbols(
        data, sym_ptr, num_syms, obj_path
    )

    totals = {name: 0 for name, _pat in PATTERNS}
    allowed_notes: list[str] = []
    violations: list[str] = []

    for idx in range(num_sections):
        offset = sec_table_offset + idx * SECTION_HEADER_SIZE
        (
            raw_sec_name,
            _vsize,
            _vaddr,
            raw_size,
            raw_ptr,
            reloc_ptr,
            _line_ptr,
            num_relocs,
            _num_lines,
            characteristics,
        ) = struct.unpack_from("<8sIIIIIIHHI", data, offset)

        if (characteristics & IMAGE_SCN_MEM_EXECUTE) == 0 or raw_size == 0:
            continue
        if raw_ptr + raw_size > len(data):
            raise ValueError(f"{obj_path}: section {idx + 1} exceeds file bounds.")

        sec_bytes = data[raw_ptr : raw_ptr + raw_size]
        counts = {name: sec_bytes.count(pat) for name, pat in PATTERNS}
        for name, cnt in counts.items():
            totals[name] += cnt

        if is_avx_obj or not any(counts.values()):
            continue

        sec_name = _resolve_section_name(raw_sec_name, data, str_tbl_offset)
        func_sym = primary_by_section.get(idx + 1, "<unknown>")
        reloc_syms = _parse_reloc_symbols(
            data, reloc_ptr, num_relocs, characteristics, sym_by_index, obj_path
        )
        is_crt_init = sec_name.startswith(".CRT") or func_sym.startswith("??__E")
        matched_guards = [
            guard for guard in RUNTIME_DISPATCH_GUARDS if any(guard in sym for sym in reloc_syms)
        ]

        hit_summary = ", ".join(f"{k}={v}" for k, v in counts.items() if v > 0)
        if not is_crt_init and matched_guards:
            guard_list = ", ".join(matched_guards)
            allowed_notes.append(
                f"INFO: allowed runtime-dispatched section in {obj_path.name}: "
                f"{sec_name} ({func_sym}) [{guard_list} guard, {hit_summary}]"
            )
        else:
            sample_relocs = ", ".join(reloc_syms[:8]) if reloc_syms else "<none>"
            reason = "CRT initializer" if is_crt_init else "missing runtime CPUID guard"
            violations.append(
                f"{obj_path.name} {sec_name} ({func_sym}): {reason}; "
                f"{hit_summary}; relocs=[{sample_relocs}]"
            )

    return totals, allowed_notes, violations


def check_obj_dir(obj_dir: Path) -> None:
    if not obj_dir.is_dir():
        raise FileNotFoundError(f"Object directory not found: {obj_dir}")

    obj_files = sorted(obj_dir.glob("*.obj"))
    if not obj_files:
        raise ValueError(f"No .obj files found in {obj_dir}")

    found_avx_obj = False
    avx_totals: dict[str, int] = {}
    all_allowed: list[str] = []
    all_violations: list[str] = []

    for obj_path in obj_files:
        is_avx_obj = obj_path.name.lower() == "applyfilteravx.obj"
        totals, allowed_notes, violations = scan_coff_obj(obj_path, is_avx_obj)
        if is_avx_obj:
            found_avx_obj = True
            avx_totals = totals
        all_allowed.extend(allowed_notes)
        all_violations.extend(violations)

    for line in all_allowed:
        print(line)

    if not found_avx_obj:
        raise ValueError(f"ApplyFilterAVX.obj not found in {obj_dir}")
    if avx_totals.get("vzeroupper", 0) < 1:
        raise ValueError(
            f"ApplyFilterAVX.obj emitted {avx_totals.get('vzeroupper', 0)} "
            "vzeroupper instructions (expected >= 1)."
        )
    if all_violations:
        details = "\n  ".join(all_violations)
        raise ValueError(
            f"Unexpected unguarded AVX/VEX instructions in non-ApplyFilterAVX object(s):\n  {details}"
        )

    print(
        f"PASS: COFF object check OK ({len(obj_files)} objects scanned; "
        f"ApplyFilterAVX.obj vzeroupper={avx_totals['vzeroupper']}, "
        f"vpxor_xmm0={avx_totals['vpxor_xmm0']}; "
        f"{len(all_allowed)} runtime-guarded section(s) allowed; "
        "0 violations)."
    )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Verify x64 SSE2 baseline and isolated per-file AVX2 codegen."
    )
    parser.add_argument(
        "--repo-root",
        default=".",
        help="Repository root path (default: current directory).",
    )
    parser.add_argument(
        "--obj-dir",
        help="Optional directory containing compiled Release|x64 *.obj files.",
    )
    args = parser.parse_args(argv)

    try:
        check_vcxproj_policies(Path(args.repo_root))
        if args.obj_dir:
            check_obj_dir(Path(args.obj_dir))
        return 0
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
