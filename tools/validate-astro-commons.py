#!/usr/bin/env python3
"""Astro_Commons constellation line data validator (SPEC_v2 Section 2.1).

Validates JSON or CSV constellation datasets (both synthetic SPEC_v2 schemas
and vendored ehjivh/Astro_Commons real data schemas) for:
  1. Missing / malformed required fields and unresolved HIP references
  2. Duplicate consecutive vertices (zero-length segments), duplicate undirected
     edges within a constellation, and duplicate CSV (constellation, line_id, seq) keys
  3. Coordinate range violations:
       ra_deg   in [0.0, 360.0)
       ra_hours in [0.0, 24.0)
       dec_deg  in [-90.0, 90.0]
  4. RA 0h/24h seam crossings (|ra2 - ra1| > 180 deg) and true spherical angular
     distance (warns on seam crossings requiring SLERP, errors on oversized segments
     exceeding --max-segment-deg or near-antipodal segments >= 179.9 deg)

Supported formats:
  - json           : Synthetic SPEC_v2 JSON (auto-dispatches mitaka-json when
                     ConstellationLines or ConstellationBoundaries is present)
  - mitaka-json    : Astro_Commons mitaka/constellation_lines*.json (HIP_<id>) and
                     mitaka/constellation_boundaries.json (EQU(ra, dec))
  - csv            : Synthetic headered CSV (polyline or edge-pair; auto-dispatches
                     astro-line-csv or astro-hip-csv for headerless real CSVs)
  - astro-line-csv : Astro_Commons constellation/line/line.csv (5-col headerless)
  - astro-hip-csv  : Astro_Commons hip/hip_constellation_line*.csv (3-col headerless)

Standard library only. Use --self-test to run synthetic verification samples.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import re
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

COORD_ROUND_DIGITS = 6
ANTIPODAL_DEG = 179.9
DEFAULT_MAX_SEGMENT_DEG = 60.0
HIP_REF_RE = re.compile(r"^HIP_(\d+)$")
EQU_REF_RE = re.compile(r"^EQU\(\s*([^,]+?)\s*,\s*([^)]+?)\s*\)$")


@dataclass
class Issue:
    severity: str  # "ERROR" | "WARN"
    code: str
    location: str
    message: str

    def to_dict(self) -> Dict[str, str]:
        return {
            "severity": self.severity,
            "code": self.code,
            "location": self.location,
            "message": self.message,
        }


@dataclass
class ValidationReport:
    source: str
    data_format: str
    constellations: int = 0
    polylines: int = 0
    segments: int = 0
    seam_crossings: int = 0
    issues: List[Issue] = field(default_factory=list)

    @property
    def error_count(self) -> int:
        return sum(1 for item in self.issues if item.severity == "ERROR")

    @property
    def warn_count(self) -> int:
        return sum(1 for item in self.issues if item.severity == "WARN")

    def add(self, severity: str, code: str, location: str, message: str) -> None:
        self.issues.append(Issue(severity=severity, code=code, location=location, message=message))

    def to_dict(self) -> Dict[str, Any]:
        return {
            "source": self.source,
            "format": self.data_format,
            "constellations": self.constellations,
            "polylines": self.polylines,
            "segments": self.segments,
            "seam_crossings": self.seam_crossings,
            "errors": self.error_count,
            "warnings": self.warn_count,
            "issues": [item.to_dict() for item in self.issues],
        }


@dataclass(frozen=True)
class Vertex:
    ra_deg: float
    dec_deg: float
    hip: Optional[int] = None


def parse_finite_float(raw: Any) -> Optional[float]:
    if raw is None or isinstance(raw, bool):
        return None
    if isinstance(raw, str):
        text = raw.strip()
        if not text:
            return None
        try:
            value = float(text)
        except ValueError:
            return None
    elif isinstance(raw, (int, float)):
        value = float(raw)
    else:
        return None
    if not math.isfinite(value):
        return None
    return value


def parse_hip(raw: Any) -> Tuple[Optional[int], bool]:
    """Return (hip_id_or_None, is_valid)."""
    if raw is None:
        return None, True
    if isinstance(raw, bool):
        return None, False
    if isinstance(raw, int):
        return (raw, True) if raw > 0 else (None, False)
    if isinstance(raw, str):
        text = raw.strip()
        if not text:
            return None, True
        try:
            value = int(text)
        except ValueError:
            return None, False
        return (value, True) if value > 0 else (None, False)
    return None, False


def ra_dec_to_unit(ra_deg: float, dec_deg: float) -> Tuple[float, float, float]:
    ra = math.radians(ra_deg)
    dec = math.radians(dec_deg)
    cos_dec = math.cos(dec)
    return (cos_dec * math.cos(ra), cos_dec * math.sin(ra), math.sin(dec))


def angular_distance_deg(v1: Vertex, v2: Vertex) -> float:
    u1 = ra_dec_to_unit(v1.ra_deg, v1.dec_deg)
    u2 = ra_dec_to_unit(v2.ra_deg, v2.dec_deg)
    dot = u1[0] * u2[0] + u1[1] * u2[1] + u1[2] * u2[2]
    dot = max(-1.0, min(1.0, dot))
    return math.degrees(math.acos(dot))


def vertex_key(v: Vertex) -> Tuple[Any, ...]:
    if v.hip is not None:
        return ("HIP", v.hip)
    return ("RADEC", round(v.ra_deg, COORD_ROUND_DIGITS), round(v.dec_deg, COORD_ROUND_DIGITS))


def check_coords(
    ra_deg_raw: Any,
    ra_hours_raw: Any,
    dec_deg_raw: Any,
    location: str,
    report: ValidationReport,
) -> Optional[Tuple[float, float]]:
    has_ra_deg = ra_deg_raw is not None and not (isinstance(ra_deg_raw, str) and not ra_deg_raw.strip())
    has_ra_hours = ra_hours_raw is not None and not (isinstance(ra_hours_raw, str) and not ra_hours_raw.strip())

    if not has_ra_deg and not has_ra_hours:
        report.add("ERROR", "MISSING_RA", location, "Missing RA coordinate (ra_deg or ra_hours required)")
        ra_deg: Optional[float] = None
    elif has_ra_deg:
        ra_deg = parse_finite_float(ra_deg_raw)
        if ra_deg is None:
            report.add("ERROR", "INVALID_RA", location, f"Non-finite or invalid ra_deg: {ra_deg_raw!r}")
        elif ra_deg < 0.0 or ra_deg >= 360.0:
            report.add("ERROR", "RA_OUT_OF_RANGE", location, f"ra_deg={ra_deg} out of [0.0, 360.0)")
            ra_deg = None
    else:
        ra_hours = parse_finite_float(ra_hours_raw)
        if ra_hours is None:
            report.add("ERROR", "INVALID_RA", location, f"Non-finite or invalid ra_hours: {ra_hours_raw!r}")
            ra_deg = None
        elif ra_hours < 0.0 or ra_hours >= 24.0:
            report.add("ERROR", "RA_OUT_OF_RANGE", location, f"ra_hours={ra_hours} out of [0.0, 24.0)")
            ra_deg = None
        else:
            ra_deg = ra_hours * 15.0

    dec_deg = parse_finite_float(dec_deg_raw)
    if dec_deg is None:
        report.add("ERROR", "MISSING_OR_INVALID_DEC", location, f"Missing or invalid dec_deg: {dec_deg_raw!r}")
    elif dec_deg < -90.0 or dec_deg > 90.0:
        report.add("ERROR", "DEC_OUT_OF_RANGE", location, f"dec_deg={dec_deg} out of [-90.0, 90.0]")
        dec_deg = None

    if ra_deg is None or dec_deg is None:
        return None
    return (ra_deg, dec_deg)


def resolve_json_vertex(
    raw: Any,
    stars: Optional[Dict[str, Dict[str, Any]]],
    location: str,
    report: ValidationReport,
) -> Optional[Vertex]:
    if not isinstance(raw, dict):
        report.add("ERROR", "INVALID_VERTEX", location, f"Expected vertex object, got {type(raw).__name__}")
        return None

    hip, hip_ok = parse_hip(raw.get("hip"))
    if not hip_ok:
        report.add("ERROR", "INVALID_HIP", location, f"Invalid HIP identifier: {raw.get('hip')!r}")
        return None

    ra_deg_raw = raw.get("ra_deg")
    ra_hours_raw = raw.get("ra_hours")
    dec_deg_raw = raw.get("dec_deg")

    if ra_deg_raw is None and ra_hours_raw is None and dec_deg_raw is None and hip is not None:
        if stars is None:
            report.add("ERROR", "MISSING_COORDS", location, f"HIP {hip} has no coordinates and no stars lookup table")
            return None
        star_entry = stars.get(str(hip))
        if not isinstance(star_entry, dict):
            report.add("ERROR", "UNRESOLVED_HIP", location, f"HIP {hip} not found in stars lookup table")
            return None
        ra_deg_raw = star_entry.get("ra_deg")
        ra_hours_raw = star_entry.get("ra_hours")
        dec_deg_raw = star_entry.get("dec_deg")
    elif stars is not None and hip is not None and str(hip) not in stars:
        report.add("ERROR", "UNRESOLVED_HIP", location, f"HIP {hip} not found in stars lookup table")

    coords = check_coords(ra_deg_raw, ra_hours_raw, dec_deg_raw, location, report)
    if coords is None:
        return None
    return Vertex(ra_deg=coords[0], dec_deg=coords[1], hip=hip)


def validate_segment(
    constellation_id: str,
    v1: Vertex,
    v2: Vertex,
    seen_edges: set[Tuple[Tuple[Any, ...], Tuple[Any, ...]]],
    location: str,
    report: ValidationReport,
    max_segment_deg: float,
    strict_seam: bool,
) -> None:
    report.segments += 1
    k1 = vertex_key(v1)
    k2 = vertex_key(v2)
    if k1 == k2:
        report.add("ERROR", "DUPLICATE_CONSECUTIVE_VERTEX", location, f"{constellation_id}: zero-length segment {k1}")
        return

    undirected = (k1, k2) if str(k1) <= str(k2) else (k2, k1)
    if undirected in seen_edges:
        report.add("ERROR", "DUPLICATE_EDGE", location, f"{constellation_id}: duplicate edge {k1} <-> {k2}")
    else:
        seen_edges.add(undirected)

    ang_deg = angular_distance_deg(v1, v2)
    if ang_deg >= ANTIPODAL_DEG:
        report.add(
            "ERROR",
            "ANTIPODAL_SEGMENT",
            location,
            f"{constellation_id}: near-antipodal segment ({ang_deg:.3f} deg) is singular for SLERP",
        )
    elif ang_deg > max_segment_deg:
        report.add(
            "ERROR",
            "SEGMENT_TOO_LONG",
            location,
            f"{constellation_id}: spherical angular distance {ang_deg:.3f} deg exceeds limit {max_segment_deg:.3f} deg",
        )

    if abs(v2.ra_deg - v1.ra_deg) > 180.0:
        report.seam_crossings += 1
        sev = "ERROR" if strict_seam else "WARN"
        report.add(
            sev,
            "RA_SEAM_CROSSING",
            location,
            f"{constellation_id}: RA 0h/24h seam crossing ({v1.ra_deg:.3f} deg -> {v2.ra_deg:.3f} deg, arc={ang_deg:.3f} deg); SLERP required",
        )


def load_stars_csv(path: Path) -> Dict[int, Tuple[float, float]]:
    """Load Astro_Commons hip/hip_constellation_line_star.csv (14-col headerless CSV).

    Columns 0..6: hip, ra_h, ra_m, ra_s, dec_d, dec_m, dec_s.
    Sign of dec is taken from leading '-' of dec_d (handles '-0').
    """
    stars: Dict[int, Tuple[float, float]] = {}
    with path.open("r", encoding="utf-8", newline="") as fp:
        reader = csv.reader(fp)
        for row_num, row in enumerate(reader, start=1):
            if not row or all(not cell.strip() for cell in row):
                continue
            if len(row) < 7:
                raise ValueError(f"{path}:{row_num}: expected at least 7 columns, got {len(row)}")
            hip = int(row[0].strip())
            ra_h = int(row[1].strip())
            ra_m = int(row[2].strip())
            ra_s = float(row[3].strip())
            dec_d_str = row[4].strip()
            dec_d = int(dec_d_str)
            dec_m = int(row[5].strip())
            dec_s = float(row[6].strip())
            ra_deg = (ra_h + ra_m / 60.0 + ra_s / 3600.0) * 15.0
            sign = -1.0 if dec_d_str.startswith("-") else 1.0
            dec_deg = sign * (abs(dec_d) + dec_m / 60.0 + dec_s / 3600.0)
            stars[hip] = (ra_deg, dec_deg)
    return stars


def load_names_csv(path: Path) -> Dict[int, str]:
    """Load Astro_Commons constellation/name/name.csv (4-col headerless CSV).

    Columns: id, abbr, latin, ja.
    Returns mapping of constellation integer ID -> IAU abbreviation.
    """
    names: Dict[int, str] = {}
    with path.open("r", encoding="utf-8", newline="") as fp:
        reader = csv.reader(fp)
        for row_num, row in enumerate(reader, start=1):
            if not row or all(not cell.strip() for cell in row):
                continue
            if len(row) < 2:
                raise ValueError(f"{path}:{row_num}: expected at least 2 columns, got {len(row)}")
            cid = int(row[0].strip())
            names[cid] = row[1].strip()
    return names


def validate_hip_segment(
    constellation_id: str,
    hip1: int,
    hip2: int,
    stars: Optional[Dict[int, Tuple[float, float]]],
    seen_edges: set[Tuple[Tuple[Any, ...], Tuple[Any, ...]]],
    location: str,
    report: ValidationReport,
    max_segment_deg: float,
    strict_seam: bool,
) -> None:
    """Validate a segment referenced by HIP identifiers (with optional coordinate lookup)."""
    if stars is None:
        report.segments += 1
        k1: Tuple[Any, ...] = ("HIP", hip1)
        k2: Tuple[Any, ...] = ("HIP", hip2)
        if k1 == k2:
            report.add(
                "ERROR",
                "DUPLICATE_CONSECUTIVE_VERTEX",
                location,
                f"{constellation_id}: zero-length segment {k1}",
            )
            return
        undirected = (k1, k2) if str(k1) <= str(k2) else (k2, k1)
        if undirected in seen_edges:
            report.add(
                "ERROR",
                "DUPLICATE_EDGE",
                location,
                f"{constellation_id}: duplicate edge {k1} <-> {k2}",
            )
        else:
            seen_edges.add(undirected)
        return

    c1 = stars.get(hip1)
    c2 = stars.get(hip2)
    if c1 is None:
        report.add("ERROR", "UNRESOLVED_HIP", location, f"{constellation_id}: HIP {hip1} not found in stars table")
    if c2 is None:
        report.add("ERROR", "UNRESOLVED_HIP", location, f"{constellation_id}: HIP {hip2} not found in stars table")

    if c1 is not None and c2 is not None:
        v1 = Vertex(ra_deg=c1[0], dec_deg=c1[1], hip=hip1)
        v2 = Vertex(ra_deg=c2[0], dec_deg=c2[1], hip=hip2)
        validate_segment(
            constellation_id,
            v1,
            v2,
            seen_edges,
            location,
            report,
            max_segment_deg,
            strict_seam,
        )
        return

    # Still perform topology checks when one or both HIP coords are missing.
    report.segments += 1
    k1 = ("HIP", hip1)
    k2 = ("HIP", hip2)
    if k1 == k2:
        report.add(
            "ERROR",
            "DUPLICATE_CONSECUTIVE_VERTEX",
            location,
            f"{constellation_id}: zero-length segment {k1}",
        )
        return
    undirected = (k1, k2) if str(k1) <= str(k2) else (k2, k1)
    if undirected in seen_edges:
        report.add(
            "ERROR",
            "DUPLICATE_EDGE",
            location,
            f"{constellation_id}: duplicate edge {k1} <-> {k2}",
        )
    else:
        seen_edges.add(undirected)


def validate_mitaka_json(
    path: Path,
    max_segment_deg: float,
    strict_seam: bool,
    stars: Optional[Dict[int, Tuple[float, float]]] = None,
    data: Optional[Dict[str, Any]] = None,
) -> ValidationReport:
    report = ValidationReport(source=str(path), data_format="mitaka-json")
    if data is None:
        try:
            loaded = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as exc:
            report.add("ERROR", "PARSE_ERROR", str(path), f"Failed to read JSON: {exc}")
            return report
        if not isinstance(loaded, dict):
            report.add("ERROR", "INVALID_ROOT", str(path), "JSON root must be an object")
            return report
        data = loaded

    has_lines = "ConstellationLines" in data
    has_bounds = "ConstellationBoundaries" in data
    if not has_lines and not has_bounds:
        report.add(
            "ERROR",
            "INVALID_ROOT",
            str(path),
            "Mitaka JSON must contain 'ConstellationLines' or 'ConstellationBoundaries'",
        )
        return report

    root_key = "ConstellationLines" if has_lines else "ConstellationBoundaries"
    entries = data.get(root_key)
    if not isinstance(entries, list):
        report.add("ERROR", "INVALID_CONSTELLATIONS", f"$.{root_key}", f"{root_key} must be an array")
        return report

    seen_keys: set[str] = set()
    saw_hip_ref = False
    for c_idx, entry in enumerate(entries):
        c_loc = f"$.{root_key}[{c_idx}]"
        if not isinstance(entry, dict):
            report.add("ERROR", "INVALID_CONSTELLATION", c_loc, "Entry must be an object")
            continue
        cnst_key = entry.get("Key")
        if not isinstance(cnst_key, str) or not cnst_key.strip():
            report.add("ERROR", "MISSING_CONSTELLATION_ID", c_loc, "Missing or empty Key")
            cnst_key = f"<missing-{c_idx}>"
        else:
            cnst_key = cnst_key.strip()
            if cnst_key in seen_keys:
                report.add("ERROR", "DUPLICATE_CONSTELLATION_ID", c_loc, f"Duplicate Key: {cnst_key}")
            seen_keys.add(cnst_key)
        report.constellations += 1

        if "LabelPos" in entry and entry["LabelPos"] is not None:
            lp = entry["LabelPos"]
            if isinstance(lp, list) and len(lp) == 2:
                check_coords(lp[0], None, lp[1], f"{c_loc}.LabelPos", report)
            else:
                report.add("ERROR", "INVALID_LABEL_POS", f"{c_loc}.LabelPos", f"{cnst_key}: LabelPos must be [ra_deg, dec_deg]")

        lines = entry.get("Lines")
        if not isinstance(lines, list):
            report.add("ERROR", "INVALID_LINES", f"{c_loc}.Lines", f"{cnst_key}: Lines must be an array")
            continue

        seen_edges: set[Tuple[Tuple[Any, ...], Tuple[Any, ...]]] = set()
        reported_missing_hips: set[int] = set()
        for l_idx, polyline in enumerate(lines):
            l_loc = f"{c_loc}.Lines[{l_idx}]"
            if not isinstance(polyline, list):
                report.add("ERROR", "INVALID_POLYLINE", l_loc, f"{cnst_key}: polyline must be an array")
                continue
            report.polylines += 1
            if len(polyline) < 2:
                report.add("ERROR", "POLYLINE_TOO_SHORT", l_loc, f"{cnst_key}: polyline has {len(polyline)} vertex (< 2)")
                continue

            parsed_verts: List[Optional[Tuple[str, Any]]] = []
            for v_idx, raw_v in enumerate(polyline):
                v_loc = f"{l_loc}[{v_idx}]"
                if not isinstance(raw_v, str):
                    report.add("ERROR", "INVALID_VERTEX", v_loc, f"Expected HIP_<id> or EQU(ra, dec) string, got {type(raw_v).__name__}")
                    parsed_verts.append(None)
                    continue
                text = raw_v.strip()
                m_hip = HIP_REF_RE.match(text)
                if m_hip:
                    hip_id = int(m_hip.group(1))
                    if hip_id <= 0:
                        report.add("ERROR", "INVALID_HIP", v_loc, f"Invalid HIP identifier: {raw_v!r}")
                        parsed_verts.append(None)
                    else:
                        saw_hip_ref = True
                        if stars is not None and hip_id not in stars and hip_id not in reported_missing_hips:
                            report.add("ERROR", "UNRESOLVED_HIP", v_loc, f"{cnst_key}: HIP {hip_id} not found in stars table")
                            reported_missing_hips.add(hip_id)
                        parsed_verts.append(("HIP", hip_id))
                    continue
                m_equ = EQU_REF_RE.match(text)
                if m_equ:
                    coords = check_coords(m_equ.group(1), None, m_equ.group(2), v_loc, report)
                    parsed_verts.append(("EQU", Vertex(coords[0], coords[1])) if coords is not None else None)
                    continue
                report.add("ERROR", "INVALID_VERTEX", v_loc, f"Unrecognized vertex string: {raw_v!r}")
                parsed_verts.append(None)

            for s_idx in range(len(parsed_verts) - 1):
                p1, p2 = parsed_verts[s_idx], parsed_verts[s_idx + 1]
                if p1 is None or p2 is None:
                    continue
                s_loc = f"{l_loc}[{s_idx}->{s_idx+1}]"
                if p1[0] == "HIP" and p2[0] == "HIP":
                    h1, h2 = int(p1[1]), int(p2[1])
                    # Avoid duplicating UNRESOLVED_HIP per segment (already emitted once per constellation/HIP).
                    if stars is not None and (h1 not in stars or h2 not in stars):
                        report.segments += 1
                        k1: Tuple[Any, ...] = ("HIP", h1)
                        k2: Tuple[Any, ...] = ("HIP", h2)
                        if k1 == k2:
                            report.add("ERROR", "DUPLICATE_CONSECUTIVE_VERTEX", s_loc, f"{cnst_key}: zero-length segment {k1}")
                        else:
                            undirected = (k1, k2) if str(k1) <= str(k2) else (k2, k1)
                            if undirected in seen_edges:
                                report.add("ERROR", "DUPLICATE_EDGE", s_loc, f"{cnst_key}: duplicate edge {k1} <-> {k2}")
                            else:
                                seen_edges.add(undirected)
                    else:
                        validate_hip_segment(
                            cnst_key, h1, h2, stars, seen_edges, s_loc,
                            report, max_segment_deg, strict_seam,
                        )
                elif p1[0] == "EQU" and p2[0] == "EQU":
                    validate_segment(
                        cnst_key, p1[1], p2[1], seen_edges, s_loc,
                        report, max_segment_deg, strict_seam,
                    )
                else:
                    report.segments += 1
                    report.add("ERROR", "MIXED_VERTEX_TYPES", s_loc, f"{cnst_key}: mixed HIP and EQU endpoints in segment")

    if saw_hip_ref and stars is None:
        report.add(
            "WARN",
            "NO_STARS_TABLE",
            str(path),
            "No --stars-csv provided; topology validated only (coordinate/seam/arc checks skipped for HIP_<id> vertices)",
        )
    return report


def validate_json(
    path: Path,
    max_segment_deg: float,
    strict_seam: bool,
    stars: Optional[Dict[int, Tuple[float, float]]] = None,
) -> ValidationReport:
    report = ValidationReport(source=str(path), data_format="json")
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        report.add("ERROR", "PARSE_ERROR", str(path), f"Failed to read JSON: {exc}")
        return report

    if not isinstance(data, dict):
        report.add("ERROR", "INVALID_ROOT", str(path), "JSON root must be an object")
        return report

    if "ConstellationLines" in data or "ConstellationBoundaries" in data:
        return validate_mitaka_json(path, max_segment_deg, strict_seam, stars=stars, data=data)

    stars_raw = data.get("stars")
    json_stars: Optional[Dict[str, Dict[str, Any]]] = None
    if stars_raw is not None:
        if not isinstance(stars_raw, dict):
            report.add("ERROR", "INVALID_STARS", "$.stars", "stars must be an object keyed by HIP id")
        else:
            json_stars = stars_raw

    constellations = data.get("constellations")
    if constellations is None:
        # Shorthand top-level lines/segments
        constellations = [
            {
                "id": data.get("id", "GLOBAL"),
                "lines": data.get("lines", []),
                "segments": data.get("segments", []),
            }
        ]
    elif not isinstance(constellations, list):
        report.add("ERROR", "INVALID_CONSTELLATIONS", "$.constellations", "constellations must be an array")
        return report

    seen_cnst_ids: set[str] = set()
    for c_idx, cnst in enumerate(constellations):
        c_loc = f"$.constellations[{c_idx}]"
        if not isinstance(cnst, dict):
            report.add("ERROR", "INVALID_CONSTELLATION", c_loc, "Constellation entry must be an object")
            continue
        cnst_id = cnst.get("id")
        if not isinstance(cnst_id, str) or not cnst_id.strip():
            report.add("ERROR", "MISSING_CONSTELLATION_ID", c_loc, "Missing or empty constellation id")
            cnst_id = f"<missing-{c_idx}>"
        else:
            cnst_id = cnst_id.strip()
            if cnst_id in seen_cnst_ids:
                report.add("ERROR", "DUPLICATE_CONSTELLATION_ID", c_loc, f"Duplicate constellation id: {cnst_id}")
            seen_cnst_ids.add(cnst_id)
        report.constellations += 1
        seen_edges: set[Tuple[Tuple[Any, ...], Tuple[Any, ...]]] = set()

        lines = cnst.get("lines")
        if lines is not None:
            if not isinstance(lines, list):
                report.add("ERROR", "INVALID_LINES", f"{c_loc}.lines", "lines must be an array")
            else:
                for l_idx, polyline in enumerate(lines):
                    l_loc = f"{c_loc}.lines[{l_idx}]"
                    if not isinstance(polyline, list):
                        report.add("ERROR", "INVALID_POLYLINE", l_loc, "Polyline must be an array of vertices")
                        continue
                    report.polylines += 1
                    if len(polyline) < 2:
                        report.add("ERROR", "POLYLINE_TOO_SHORT", l_loc, f"{cnst_id}: polyline has {len(polyline)} vertex (< 2)")
                        continue
                    resolved: List[Optional[Vertex]] = [
                        resolve_json_vertex(v, json_stars, f"{l_loc}[{v_idx}]", report)
                        for v_idx, v in enumerate(polyline)
                    ]
                    for s_idx in range(len(resolved) - 1):
                        v1, v2 = resolved[s_idx], resolved[s_idx + 1]
                        if v1 is not None and v2 is not None:
                            validate_segment(
                                cnst_id, v1, v2, seen_edges, f"{l_loc}[{s_idx}->{s_idx+1}]",
                                report, max_segment_deg, strict_seam,
                            )

        segments = cnst.get("segments")
        if segments is not None:
            if not isinstance(segments, list):
                report.add("ERROR", "INVALID_SEGMENTS", f"{c_loc}.segments", "segments must be an array")
            else:
                for s_idx, seg in enumerate(segments):
                    s_loc = f"{c_loc}.segments[{s_idx}]"
                    if not isinstance(seg, dict) or "from" not in seg or "to" not in seg:
                        report.add("ERROR", "INVALID_SEGMENT", s_loc, "Segment must be an object with 'from' and 'to'")
                        continue
                    v1 = resolve_json_vertex(seg["from"], json_stars, f"{s_loc}.from", report)
                    v2 = resolve_json_vertex(seg["to"], json_stars, f"{s_loc}.to", report)
                    if v1 is not None and v2 is not None:
                        validate_segment(cnst_id, v1, v2, seen_edges, s_loc, report, max_segment_deg, strict_seam)

    return report


def _is_astro_line_row(row: List[str]) -> bool:
    if len(row) != 5:
        return False
    try:
        cid = int(row[0].strip())
    except ValueError:
        return False
    if cid <= 0:
        return False
    return all(parse_finite_float(cell) is not None for cell in row[1:5])


def _is_astro_hip_row(row: List[str]) -> bool:
    if len(row) != 3:
        return False
    col0 = row[0].strip()
    if not col0:
        return False
    # Must not look like a pure integer ID.
    try:
        int(col0)
        return False
    except ValueError:
        pass
    try:
        int(row[1].strip())
        int(row[2].strip())
    except ValueError:
        return False
    return True


def validate_astro_line_csv(
    path: Path,
    max_segment_deg: float,
    strict_seam: bool,
    names: Optional[Dict[int, str]] = None,
) -> ValidationReport:
    report = ValidationReport(source=str(path), data_format="astro-line-csv")
    try:
        with path.open("r", encoding="utf-8", newline="") as fp:
            rows = list(csv.reader(fp))
    except OSError as exc:
        report.add("ERROR", "PARSE_ERROR", str(path), f"Failed to read CSV: {exc}")
        return report

    seen_cnst: set[str] = set()
    seen_edges_map: Dict[str, set[Tuple[Tuple[Any, ...], Tuple[Any, ...]]]] = {}
    reported_unknown_ids: set[int] = set()
    for row_num, row in enumerate(rows, start=1):
        if not row or all(not cell.strip() for cell in row):
            continue
        loc = f"{path.name}:row {row_num}"
        if len(row) != 5:
            report.add("ERROR", "INVALID_ROW", loc, f"Expected 5 columns (id, ra1, dec1, ra2, dec2), got {len(row)}")
            continue
        cid_raw = row[0].strip()
        try:
            cid = int(cid_raw)
        except ValueError:
            report.add("ERROR", "INVALID_CONSTELLATION_ID", loc, f"Invalid integer constellation ID: {cid_raw!r}")
            continue
        if cid <= 0:
            report.add("ERROR", "INVALID_CONSTELLATION_ID", loc, f"Constellation ID must be positive: {cid}")
            continue
        if names is not None:
            abbr = names.get(cid)
            if abbr is None:
                if cid not in reported_unknown_ids:
                    report.add("ERROR", "UNKNOWN_CONSTELLATION_ID", loc, f"Constellation ID {cid} not found in names table")
                    reported_unknown_ids.add(cid)
                cnst_label = str(cid)
            else:
                cnst_label = f"{cid} ({abbr})"
        else:
            cnst_label = str(cid)

        seen_cnst.add(cnst_label)
        seen_edges = seen_edges_map.setdefault(cnst_label, set())
        c1 = check_coords(row[1], None, row[2], f"{loc}:p1", report)
        c2 = check_coords(row[3], None, row[4], f"{loc}:p2", report)
        if c1 is not None and c2 is not None:
            validate_segment(
                cnst_label,
                Vertex(c1[0], c1[1]),
                Vertex(c2[0], c2[1]),
                seen_edges,
                loc,
                report,
                max_segment_deg,
                strict_seam,
            )

    report.constellations = len(seen_cnst)
    return report


def validate_astro_hip_csv(
    path: Path,
    max_segment_deg: float,
    strict_seam: bool,
    stars: Optional[Dict[int, Tuple[float, float]]] = None,
) -> ValidationReport:
    report = ValidationReport(source=str(path), data_format="astro-hip-csv")
    try:
        with path.open("r", encoding="utf-8", newline="") as fp:
            rows = list(csv.reader(fp))
    except OSError as exc:
        report.add("ERROR", "PARSE_ERROR", str(path), f"Failed to read CSV: {exc}")
        return report

    seen_cnst: set[str] = set()
    seen_edges_map: Dict[str, set[Tuple[Tuple[Any, ...], Tuple[Any, ...]]]] = {}
    for row_num, row in enumerate(rows, start=1):
        if not row or all(not cell.strip() for cell in row):
            continue
        loc = f"{path.name}:row {row_num}"
        if len(row) != 3:
            report.add("ERROR", "INVALID_ROW", loc, f"Expected 3 columns (abbr, hip1, hip2), got {len(row)}")
            continue
        abbr = row[0].strip()
        if not abbr:
            report.add("ERROR", "MISSING_CONSTELLATION_ID", loc, "Missing constellation abbreviation")
            continue
        hip1, ok1 = parse_hip(row[1])
        hip2, ok2 = parse_hip(row[2])
        if not ok1 or hip1 is None:
            report.add("ERROR", "INVALID_HIP", loc, f"{abbr}: invalid HIP id {row[1]!r}")
        if not ok2 or hip2 is None:
            report.add("ERROR", "INVALID_HIP", loc, f"{abbr}: invalid HIP id {row[2]!r}")
        seen_cnst.add(abbr)
        if not ok1 or not ok2 or hip1 is None or hip2 is None:
            continue
        seen_edges = seen_edges_map.setdefault(abbr, set())
        validate_hip_segment(
            abbr, hip1, hip2, stars, seen_edges, loc,
            report, max_segment_deg, strict_seam,
        )

    report.constellations = len(seen_cnst)
    if stars is None:
        report.add(
            "WARN",
            "NO_STARS_TABLE",
            str(path),
            "No --stars-csv provided; topology validated only (coordinate/seam/arc checks skipped for HIP pairs)",
        )
    return report


def validate_csv(
    path: Path,
    max_segment_deg: float,
    strict_seam: bool,
    stars: Optional[Dict[int, Tuple[float, float]]] = None,
    names: Optional[Dict[int, str]] = None,
) -> ValidationReport:
    report = ValidationReport(source=str(path), data_format="csv")
    try:
        with path.open("r", encoding="utf-8", newline="") as fp:
            reader = csv.DictReader(fp)
            if reader.fieldnames is None:
                report.add("ERROR", "EMPTY_CSV", str(path), "CSV file has no header row")
                return report
            fields = {name.strip() for name in reader.fieldnames if name is not None}
            rows = list(reader)
    except OSError as exc:
        report.add("ERROR", "PARSE_ERROR", str(path), f"Failed to read CSV: {exc}")
        return report

    is_edge_schema = {"constellation", "dec1_deg", "dec2_deg"}.issubset(fields) and (
        ({"ra1_deg", "ra2_deg"}.issubset(fields)) or ({"ra1_hours", "ra2_hours"}.issubset(fields))
    )
    is_polyline_schema = {"constellation", "line_id", "seq", "dec_deg"}.issubset(fields) and (
        "ra_deg" in fields or "ra_hours" in fields
    )

    if not is_edge_schema and not is_polyline_schema:
        # Check for headerless Astro_Commons CSV formats on the first non-empty row.
        try:
            with path.open("r", encoding="utf-8", newline="") as fp:
                first_row = next(
                    (r for r in csv.reader(fp) if r and any(cell.strip() for cell in r)),
                    None,
                )
        except OSError as exc:
            report.add("ERROR", "PARSE_ERROR", str(path), f"Failed to read CSV: {exc}")
            return report
        if first_row is not None and _is_astro_line_row(first_row):
            return validate_astro_line_csv(path, max_segment_deg, strict_seam, names=names)
        if first_row is not None and _is_astro_hip_row(first_row):
            return validate_astro_hip_csv(path, max_segment_deg, strict_seam, stars=stars)
        report.add(
            "ERROR",
            "INVALID_CSV_SCHEMA",
            str(path),
            f"Unrecognized CSV columns: {sorted(fields)}",
        )
        return report

    seen_cnst: set[str] = set()
    seen_edges_map: Dict[str, set[Tuple[Tuple[Any, ...], Tuple[Any, ...]]]] = {}

    if is_edge_schema:
        for row_num, row in enumerate(rows, start=2):
            loc = f"{path.name}:row {row_num}"
            cnst_id = (row.get("constellation") or "").strip()
            if not cnst_id:
                report.add("ERROR", "MISSING_CONSTELLATION_ID", loc, "Missing constellation column")
                continue
            seen_cnst.add(cnst_id)
            seen_edges = seen_edges_map.setdefault(cnst_id, set())
            c1 = check_coords(row.get("ra1_deg"), row.get("ra1_hours"), row.get("dec1_deg"), f"{loc}:p1", report)
            c2 = check_coords(row.get("ra2_deg"), row.get("ra2_hours"), row.get("dec2_deg"), f"{loc}:p2", report)
            if c1 is not None and c2 is not None:
                validate_segment(
                    cnst_id,
                    Vertex(c1[0], c1[1]),
                    Vertex(c2[0], c2[1]),
                    seen_edges,
                    loc,
                    report,
                    max_segment_deg,
                    strict_seam,
                )
        report.constellations = len(seen_cnst)
        return report

    # Polyline schema
    grouped: Dict[Tuple[str, str], List[Tuple[int, str, Optional[Vertex]]]] = {}
    seen_seq_keys: set[Tuple[str, str, int]] = set()
    for row_num, row in enumerate(rows, start=2):
        loc = f"{path.name}:row {row_num}"
        cnst_id = (row.get("constellation") or "").strip()
        line_id = (row.get("line_id") or "").strip()
        seq_raw = (row.get("seq") or "").strip()
        if not cnst_id or not line_id or not seq_raw:
            report.add("ERROR", "MISSING_FIELD", loc, "Missing constellation, line_id, or seq")
            continue
        try:
            seq = int(seq_raw)
        except ValueError:
            report.add("ERROR", "INVALID_SEQ", loc, f"Invalid integer seq: {seq_raw!r}")
            continue
        seq_key = (cnst_id, line_id, seq)
        if seq_key in seen_seq_keys:
            report.add("ERROR", "DUPLICATE_SEQ", loc, f"Duplicate (constellation, line_id, seq): {seq_key}")
            continue
        seen_seq_keys.add(seq_key)

        hip, hip_ok = parse_hip(row.get("hip"))
        if not hip_ok:
            report.add("ERROR", "INVALID_HIP", loc, f"Invalid HIP id: {row.get('hip')!r}")
            vertex: Optional[Vertex] = None
        else:
            coords = check_coords(row.get("ra_deg"), row.get("ra_hours"), row.get("dec_deg"), loc, report)
            vertex = Vertex(coords[0], coords[1], hip=hip) if coords is not None else None

        seen_cnst.add(cnst_id)
        grouped.setdefault((cnst_id, line_id), []).append((seq, loc, vertex))

    report.constellations = len(seen_cnst)
    for (cnst_id, line_id), items in grouped.items():
        items.sort(key=lambda item: item[0])
        report.polylines += 1
        if len(items) < 2:
            report.add("ERROR", "POLYLINE_TOO_SHORT", f"{cnst_id}:{line_id}", "Polyline has fewer than 2 vertices")
            continue
        seen_edges = seen_edges_map.setdefault(cnst_id, set())
        for idx in range(len(items) - 1):
            _, loc1, v1 = items[idx]
            _, loc2, v2 = items[idx + 1]
            if v1 is not None and v2 is not None:
                validate_segment(
                    cnst_id, v1, v2, seen_edges, f"{cnst_id}:{line_id} ({loc1}->{loc2})",
                    report, max_segment_deg, strict_seam,
                )
    return report


def validate_file(
    path: Path,
    fmt: str = "auto",
    max_segment_deg: float = DEFAULT_MAX_SEGMENT_DEG,
    strict_seam: bool = False,
    stars: Optional[Dict[int, Tuple[float, float]]] = None,
    names: Optional[Dict[int, str]] = None,
) -> ValidationReport:
    chosen = fmt
    if chosen == "auto":
        suffix = path.suffix.lower()
        if suffix == ".json":
            chosen = "json"
        elif suffix == ".csv":
            chosen = "csv"
        else:
            rep = ValidationReport(source=str(path), data_format="unknown")
            rep.add("ERROR", "UNKNOWN_FORMAT", str(path), f"Cannot infer format from extension: {path.suffix!r}")
            return rep
    if chosen == "json":
        return validate_json(path, max_segment_deg, strict_seam, stars=stars)
    if chosen == "mitaka-json":
        return validate_mitaka_json(path, max_segment_deg, strict_seam, stars=stars)
    if chosen == "csv":
        return validate_csv(path, max_segment_deg, strict_seam, stars=stars, names=names)
    if chosen == "astro-line-csv":
        return validate_astro_line_csv(path, max_segment_deg, strict_seam, names=names)
    if chosen == "astro-hip-csv":
        return validate_astro_hip_csv(path, max_segment_deg, strict_seam, stars=stars)
    rep = ValidationReport(source=str(path), data_format=chosen)
    rep.add("ERROR", "UNKNOWN_FORMAT", str(path), f"Unsupported format: {chosen}")
    return rep


def has_code(report: ValidationReport, code: str) -> bool:
    return any(issue.code == code for issue in report.issues)


def run_self_test() -> int:
    failures: List[str] = []

    def expect(cond: bool, msg: str) -> None:
        if not cond:
            failures.append(msg)

    with tempfile.TemporaryDirectory(prefix="astro-commons-selftest-") as tmp:
        root = Path(tmp)

        # 1. Valid JSON including RA 0h/24h seam crossing (Peg: 358.5 -> 1.8, arc ~ 3.2 deg)
        valid_json = root / "valid.json"
        valid_json.write_text(
            json.dumps(
                {
                    "coordinate_frame": "ICRS",
                    "stars": {
                        "379": {"ra_deg": 1.23, "dec_deg": 28.91},
                        "677": {"ra_deg": 2.09, "dec_deg": 29.09},
                    },
                    "constellations": [
                        {
                            "id": "And",
                            "lines": [[{"hip": 379}, {"hip": 677}]],
                        },
                        {
                            "id": "Peg",
                            "segments": [
                                {
                                    "from": {"ra_hours": 23.9, "dec_deg": 15.2},
                                    "to": {"ra_hours": 0.12, "dec_deg": 15.4},
                                }
                            ],
                        },
                    ],
                }
            ),
            encoding="utf-8",
        )
        rep = validate_file(valid_json)
        expect(rep.error_count == 0, f"valid_json expected 0 errors, got {rep.error_count}: {rep.issues}")
        expect(rep.seam_crossings == 1, f"valid_json expected 1 seam crossing, got {rep.seam_crossings}")
        expect(has_code(rep, "RA_SEAM_CROSSING"), "valid_json expected RA_SEAM_CROSSING warning")

        rep_strict = validate_file(valid_json, strict_seam=True)
        expect(rep_strict.error_count == 1, f"valid_json --strict-seam expected 1 error, got {rep_strict.error_count}")

        # 2. Invalid JSON covering missing, duplicate, range, unresolved HIP, oversized, antipodal
        invalid_json = root / "invalid.json"
        invalid_json.write_text(
            json.dumps(
                {
                    "stars": {"100": {"ra_deg": 10.0, "dec_deg": 20.0}},
                    "constellations": [
                        {
                            "id": "Bad",
                            "lines": [
                                [{"hip": 100}],
                                [{"hip": 999}],
                                [
                                    {"ra_deg": 10.0, "dec_deg": 20.0},
                                    {"ra_deg": 10.0, "dec_deg": 20.0},
                                    {"ra_deg": 15.0, "dec_deg": 25.0},
                                    {"ra_deg": 10.0, "dec_deg": 20.0},
                                ],
                                [
                                    {"ra_deg": 360.0, "dec_deg": 0.0},
                                    {"ra_deg": 10.0, "dec_deg": 95.0},
                                ],
                            ],
                            "segments": [
                                {
                                    "from": {"ra_deg": 0.0, "dec_deg": 0.0},
                                    "to": {"ra_deg": 120.0, "dec_deg": 0.0},
                                },
                                {
                                    "from": {"ra_deg": 0.0, "dec_deg": 0.0},
                                    "to": {"ra_deg": 180.0, "dec_deg": 0.0},
                                },
                            ],
                        }
                    ],
                }
            ),
            encoding="utf-8",
        )
        rep = validate_file(invalid_json)
        for code in (
            "POLYLINE_TOO_SHORT",
            "DUPLICATE_CONSECUTIVE_VERTEX",
            "DUPLICATE_EDGE",
            "RA_OUT_OF_RANGE",
            "DEC_OUT_OF_RANGE",
            "SEGMENT_TOO_LONG",
            "ANTIPODAL_SEGMENT",
        ):
            expect(has_code(rep, code), f"invalid_json missing expected code {code}")

        # Test unresolved HIP inside a valid-length polyline
        bad_hip_json = root / "bad_hip.json"
        bad_hip_json.write_text(
            json.dumps(
                {
                    "stars": {"100": {"ra_deg": 10.0, "dec_deg": 20.0}},
                    "constellations": [
                        {"id": "Hip", "lines": [[{"hip": 100}, {"hip": 999}]]}
                    ],
                }
            ),
            encoding="utf-8",
        )
        rep = validate_file(bad_hip_json)
        expect(has_code(rep, "UNRESOLVED_HIP"), "bad_hip_json missing expected code UNRESOLVED_HIP")

        # 3. Valid CSV polyline schema (with 0h/24h seam crossing)
        valid_csv = root / "valid_poly.csv"
        valid_csv.write_text(
            "constellation,line_id,seq,ra_deg,dec_deg,hip\n"
            "Peg,0,0,358.5,15.2,113881\n"
            "Peg,0,1,1.8,15.4,1067\n"
            "And,0,0,1.23,28.91,379\n"
            "And,0,1,2.09,29.09,677\n",
            encoding="utf-8",
        )
        rep = validate_file(valid_csv)
        expect(rep.error_count == 0, f"valid_csv expected 0 errors, got {rep.error_count}: {rep.issues}")
        expect(rep.seam_crossings == 1, f"valid_csv expected 1 seam crossing, got {rep.seam_crossings}")

        # 4. Invalid CSV polyline schema (duplicate seq, missing coord, out-of-range dec)
        invalid_csv = root / "invalid_poly.csv"
        invalid_csv.write_text(
            "constellation,line_id,seq,ra_deg,dec_deg,hip\n"
            "Ori,0,0,85.0,-1.0,26311\n"
            "Ori,0,0,86.0,-2.0,26727\n"
            "Ori,0,1,,92.0,26727\n",
            encoding="utf-8",
        )
        rep = validate_file(invalid_csv)
        expect(has_code(rep, "DUPLICATE_SEQ"), "invalid_csv missing DUPLICATE_SEQ")
        expect(has_code(rep, "MISSING_RA"), "invalid_csv missing MISSING_RA")
        expect(has_code(rep, "DEC_OUT_OF_RANGE"), "invalid_csv missing DEC_OUT_OF_RANGE")

        # 5. CSV edge-pair schema (valid seam crossing + duplicate reversed edge)
        edge_csv = root / "edges.csv"
        edge_csv.write_text(
            "constellation,ra1_deg,dec1_deg,ra2_deg,dec2_deg\n"
            "Peg,358.5,15.2,1.8,15.4\n"
            "Peg,1.8,15.4,358.5,15.2\n",
            encoding="utf-8",
        )
        rep = validate_file(edge_csv)
        expect(rep.seam_crossings == 2, f"edge_csv expected 2 seam crossings, got {rep.seam_crossings}")
        expect(has_code(rep, "DUPLICATE_EDGE"), "edge_csv missing DUPLICATE_EDGE")

        # Prepare synthetic stars CSV (14-col headerless) and names CSV (4-col headerless)
        stars_csv = root / "hip_stars.csv"
        stars_csv.write_text(
            "100,23,54,0.0,15,12,0.0,2.5,10.0,0.0,0.0,0.0,0.0,A0V\n"
            "200,0,7,12.0,15,24,0.0,2.8,12.0,0.0,0.0,0.0,0.0,B2IV\n"
            "300,0,10,0.0,-0,30,0.0,3.1,8.0,0.0,0.0,0.0,0.0,G2V\n",
            encoding="utf-8",
        )
        stars_map = load_stars_csv(stars_csv)
        expect(abs(stars_map[100][0] - 358.5) < 1e-6, "stars_csv RA conversion failed for HIP 100")
        expect(abs(stars_map[300][1] - (-0.5)) < 1e-6, "stars_csv negative-zero dec sign failed for HIP 300")

        names_csv = root / "names.csv"
        names_csv.write_text(
            "1,And,Andromeda,アンドロメダ\n"
            "2,Peg,Pegasus,ペガスス\n",
            encoding="utf-8",
        )
        names_map = load_names_csv(names_csv)

        # 6. mitaka-json ConstellationLines (HIP_<id> with and without stars table)
        mitaka_lines = root / "constellation_lines.json"
        mitaka_lines.write_text(
            json.dumps(
                {
                    "ConstellationLines": [
                        {
                            "Key": "CNST_Peg",
                            "LabelKey": "CNST_Peg",
                            "LabelPos": [350.0, 20.0],
                            "Lines": [
                                ["HIP_100", "HIP_200", "HIP_100"],
                                ["HIP_300", "HIP_300"],
                                ["HIP_200", "HIP_999"],
                            ],
                        }
                    ]
                }
            ),
            encoding="utf-8",
        )
        rep = validate_file(mitaka_lines, stars=stars_map)
        expect(rep.data_format == "mitaka-json", f"mitaka_lines expected mitaka-json, got {rep.data_format}")
        expect(rep.seam_crossings == 2, f"mitaka_lines expected 2 seam crossings, got {rep.seam_crossings}")
        for code in ("DUPLICATE_EDGE", "DUPLICATE_CONSECUTIVE_VERTEX", "UNRESOLVED_HIP"):
            expect(has_code(rep, code), f"mitaka_lines missing expected code {code}")

        rep_no_stars = validate_file(mitaka_lines)
        expect(has_code(rep_no_stars, "NO_STARS_TABLE"), "mitaka_lines without stars expected NO_STARS_TABLE")
        expect(not has_code(rep_no_stars, "UNRESOLVED_HIP"), "mitaka_lines without stars should not emit UNRESOLVED_HIP")
        expect(has_code(rep_no_stars, "DUPLICATE_EDGE"), "mitaka_lines without stars should still detect DUPLICATE_EDGE")

        # 7. mitaka-json ConstellationBoundaries (EQU(ra, dec))
        mitaka_bounds = root / "constellation_boundaries.json"
        mitaka_bounds.write_text(
            json.dumps(
                {
                    "ConstellationBoundaries": [
                        {
                            "Key": "CNST_And",
                            "LabelKey": "CNST_And",
                            "LabelPos": [10.0, 38.0],
                            "Lines": [
                                [
                                    "EQU(359.5, 35.0)",
                                    "EQU(0.5, 35.0)",
                                    "EQU(0.5, 36.0)",
                                    "EQU(359.5, 35.0)",
                                ],
                                [
                                    "EQU(10.0, 20.0)",
                                    "BAD_VERTEX",
                                ],
                            ],
                        }
                    ]
                }
            ),
            encoding="utf-8",
        )
        rep = validate_file(mitaka_bounds)
        expect(rep.data_format == "mitaka-json", f"mitaka_bounds expected mitaka-json, got {rep.data_format}")
        expect(rep.seam_crossings == 2, f"mitaka_bounds expected 2 seam crossings, got {rep.seam_crossings}")
        expect(has_code(rep, "INVALID_VERTEX"), "mitaka_bounds missing INVALID_VERTEX")

        # 8. astro-line-csv (5-col headerless) with names table
        astro_line = root / "line.csv"
        astro_line.write_text(
            "2,358.5,15.2,1.8,15.4\n"
            "2,1.8,15.4,358.5,15.2\n"
            "99,10.0,20.0,11.0,21.0\n",
            encoding="utf-8",
        )
        rep = validate_file(astro_line, names=names_map)
        expect(rep.data_format == "astro-line-csv", f"astro_line expected astro-line-csv, got {rep.data_format}")
        expect(rep.seam_crossings == 2, f"astro_line expected 2 seam crossings, got {rep.seam_crossings}")
        expect(has_code(rep, "DUPLICATE_EDGE"), "astro_line missing DUPLICATE_EDGE")
        expect(has_code(rep, "UNKNOWN_CONSTELLATION_ID"), "astro_line missing UNKNOWN_CONSTELLATION_ID")

        # 9. astro-hip-csv (3-col headerless) with and without stars table
        astro_hip = root / "hip_constellation_line.csv"
        astro_hip.write_text(
            "Peg,100,200\n"
            "Peg,200,100\n"
            "Aql,300,300\n"
            "And,200,999\n",
            encoding="utf-8",
        )
        rep = validate_file(astro_hip, stars=stars_map)
        expect(rep.data_format == "astro-hip-csv", f"astro_hip expected astro-hip-csv, got {rep.data_format}")
        expect(rep.seam_crossings == 2, f"astro_hip expected 2 seam crossings, got {rep.seam_crossings}")
        for code in ("DUPLICATE_EDGE", "DUPLICATE_CONSECUTIVE_VERTEX", "UNRESOLVED_HIP"):
            expect(has_code(rep, code), f"astro_hip missing expected code {code}")

        rep_no_stars = validate_file(astro_hip)
        expect(has_code(rep_no_stars, "NO_STARS_TABLE"), "astro_hip without stars expected NO_STARS_TABLE")
        expect(has_code(rep_no_stars, "DUPLICATE_EDGE"), "astro_hip without stars should still detect DUPLICATE_EDGE")
        expect(has_code(rep_no_stars, "DUPLICATE_CONSECUTIVE_VERTEX"), "astro_hip without stars should still detect self-loop")

    if failures:
        print(f"self-test FAILED ({len(failures)} failure(s)):", file=sys.stderr)
        for msg in failures:
            print(f"  - {msg}", file=sys.stderr)
        return 1

    print("validate-astro-commons self-test: ALL 9 synthetic suites PASSED")
    return 0


def print_report(report: ValidationReport) -> None:
    print(f"Source: {report.source} (format={report.data_format})")
    print(
        f"Stats : constellations={report.constellations}, polylines={report.polylines}, "
        f"segments={report.segments}, seam_crossings={report.seam_crossings}"
    )
    print(f"Result: errors={report.error_count}, warnings={report.warn_count}")
    for issue in report.issues:
        print(f"  [{issue.severity}] {issue.code} @ {issue.location}: {issue.message}")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Validate Astro_Commons constellation line data (JSON/CSV and vendored real formats).",
    )
    parser.add_argument("path", nargs="?", type=Path, help="Input JSON or CSV file path")
    parser.add_argument(
        "--format",
        dest="fmt",
        choices=("auto", "json", "csv", "mitaka-json", "astro-line-csv", "astro-hip-csv"),
        default="auto",
    )
    parser.add_argument(
        "--stars-csv",
        type=Path,
        default=None,
        help="Optional hip/hip_constellation_line_star.csv (14-col headerless) for HIP coordinate resolution",
    )
    parser.add_argument(
        "--names-csv",
        type=Path,
        default=None,
        help="Optional constellation/name/name.csv (4-col headerless) for constellation ID validation/labels",
    )
    parser.add_argument("--max-segment-deg", type=float, default=DEFAULT_MAX_SEGMENT_DEG)
    parser.add_argument("--strict-seam", action="store_true", help="Treat RA 0h/24h seam crossings as errors")
    parser.add_argument("--json-report", type=Path, default=None, help="Optional JSON report output path")
    parser.add_argument("--self-test", action="store_true", help="Run built-in synthetic test suite")
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)

    if args.self_test:
        return run_self_test()

    if args.path is None:
        parser.error("Input path is required unless --self-test is specified")

    stars: Optional[Dict[int, Tuple[float, float]]] = None
    if args.stars_csv is not None:
        stars = load_stars_csv(args.stars_csv)

    names: Optional[Dict[int, str]] = None
    if args.names_csv is not None:
        names = load_names_csv(args.names_csv)

    report = validate_file(
        args.path,
        fmt=args.fmt,
        max_segment_deg=args.max_segment_deg,
        strict_seam=args.strict_seam,
        stars=stars,
        names=names,
    )
    print_report(report)
    if args.json_report is not None:
        args.json_report.write_text(
            json.dumps(report.to_dict(), indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8",
        )
    return 1 if report.error_count > 0 else 0


if __name__ == "__main__":
    raise SystemExit(main())
