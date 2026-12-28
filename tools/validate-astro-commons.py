#!/usr/bin/env python3
"""Astro_Commons constellation line data validator (SPEC_v2 Section 2.1).

Validates JSON or CSV constellation datasets for:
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

Standard library only. Use --self-test to run synthetic verification samples.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, Iterable, List, Optional, Sequence, Tuple

COORD_ROUND_DIGITS = 6
ANTIPODAL_DEG = 179.9
DEFAULT_MAX_SEGMENT_DEG = 60.0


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


def validate_json(
    path: Path,
    max_segment_deg: float,
    strict_seam: bool,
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

    stars_raw = data.get("stars")
    stars: Optional[Dict[str, Dict[str, Any]]] = None
    if stars_raw is not None:
        if not isinstance(stars_raw, dict):
            report.add("ERROR", "INVALID_STARS", "$.stars", "stars must be an object keyed by HIP id")
        else:
            stars = stars_raw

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
                        resolve_json_vertex(v, stars, f"{l_loc}[{v_idx}]", report)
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
                    v1 = resolve_json_vertex(seg["from"], stars, f"{s_loc}.from", report)
                    v2 = resolve_json_vertex(seg["to"], stars, f"{s_loc}.to", report)
                    if v1 is not None and v2 is not None:
                        validate_segment(cnst_id, v1, v2, seen_edges, s_loc, report, max_segment_deg, strict_seam)

    return report


def validate_csv(
    path: Path,
    max_segment_deg: float,
    strict_seam: bool,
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
        return validate_json(path, max_segment_deg, strict_seam)
    if chosen == "csv":
        return validate_csv(path, max_segment_deg, strict_seam)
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

    if failures:
        print(f"self-test FAILED ({len(failures)} failure(s)):", file=sys.stderr)
        for msg in failures:
            print(f"  - {msg}", file=sys.stderr)
        return 1

    print("validate-astro-commons self-test: ALL 5 synthetic suites PASSED")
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
        description="Validate Astro_Commons constellation line data (JSON/CSV).",
    )
    parser.add_argument("path", nargs="?", type=Path, help="Input JSON or CSV file path")
    parser.add_argument("--format", dest="fmt", choices=("auto", "json", "csv"), default="auto")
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

    report = validate_file(
        args.path,
        fmt=args.fmt,
        max_segment_deg=args.max_segment_deg,
        strict_seam=args.strict_seam,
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
