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
   - Verifies every other .obj emits 0 occurrences of vzeroupper (C5 F8 77)
     and vpxor xmm0, xmm0, xmm0 (C5 F9 EF C0) in executable sections.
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
IMAGE_SCN_MEM_EXECUTE = 0x20000000

PAT_VZEROUPPER = b"\xC5\xF8\x77"
PAT_VPXOR_XMM0 = b"\xC5\xF9\xEF\xC0"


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


def scan_coff_obj(obj_path: Path) -> tuple[int, int]:
    """Return (vzeroupper_count, vpxor_xmm0_count) across executable sections."""
    data = obj_path.read_bytes()
    if len(data) < COFF_HEADER_SIZE:
        raise ValueError(f"{obj_path}: file too small ({len(data)} bytes) for COFF header.")

    machine, num_sections, _ts, _sym_ptr, _num_syms, opt_hdr_size, _chars = struct.unpack_from(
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

    vzeroupper_hits = 0
    vpxor_hits = 0
    for idx in range(num_sections):
        offset = sec_table_offset + idx * SECTION_HEADER_SIZE
        (
            _name,
            _vsize,
            _vaddr,
            raw_size,
            raw_ptr,
            _reloc_ptr,
            _line_ptr,
            _num_relocs,
            _num_lines,
            characteristics,
        ) = struct.unpack_from("<8sIIIIIIHHI", data, offset)

        if (characteristics & IMAGE_SCN_MEM_EXECUTE) == 0 or raw_size == 0:
            continue
        if raw_ptr + raw_size > len(data):
            raise ValueError(f"{obj_path}: section {idx} exceeds file bounds.")

        sec_bytes = data[raw_ptr : raw_ptr + raw_size]
        vzeroupper_hits += sec_bytes.count(PAT_VZEROUPPER)
        vpxor_hits += sec_bytes.count(PAT_VPXOR_XMM0)

    return vzeroupper_hits, vpxor_hits


def check_obj_dir(obj_dir: Path) -> None:
    if not obj_dir.is_dir():
        raise FileNotFoundError(f"Object directory not found: {obj_dir}")

    obj_files = sorted(obj_dir.glob("*.obj"))
    if not obj_files:
        raise ValueError(f"No .obj files found in {obj_dir}")

    found_avx_obj = False
    avx_vzeroupper = 0
    avx_vpxor = 0
    violations: list[str] = []

    for obj_path in obj_files:
        vz_hits, vp_hits = scan_coff_obj(obj_path)
        if obj_path.name.lower() == "applyfilteravx.obj":
            found_avx_obj = True
            avx_vzeroupper = vz_hits
            avx_vpxor = vp_hits
        elif vz_hits > 0 or vp_hits > 0:
            violations.append(
                f"{obj_path.name}: vzeroupper={vz_hits}, vpxor_xmm0={vp_hits}"
            )

    if not found_avx_obj:
        raise ValueError(f"ApplyFilterAVX.obj not found in {obj_dir}")
    if avx_vzeroupper < 1:
        raise ValueError(
            f"ApplyFilterAVX.obj emitted {avx_vzeroupper} vzeroupper instructions (expected >= 1)."
        )
    if violations:
        details = "\n  ".join(violations)
        raise ValueError(
            f"Unexpected AVX/VEX instructions in non-ApplyFilterAVX object(s):\n  {details}"
        )

    print(
        f"PASS: COFF object check OK ({len(obj_files)} objects scanned; "
        f"ApplyFilterAVX.obj vzeroupper={avx_vzeroupper}, vpxor_xmm0={avx_vpxor}; "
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
