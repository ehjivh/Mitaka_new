/**************************************************************************************************
Mitaka_new — Astro_Commons Normalized Loader (SPEC_v2 Section 2)

Copyright (c) 2007-2016 Tsunehiko Kato and 4D2U Project, National Astronomical Observatory of Japan
Copyright (c) 2026 Mitaka_new contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
***************************************************************************************************/
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace mitaka::core {

struct Vec3d {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct HipStarCoord {
    int32_t hip_id = 0;
    double ra_deg = 0.0;
    double dec_deg = 0.0;
};

using HipStarCatalog = std::unordered_map<int32_t, HipStarCoord>;

struct ConstellationVertex {
    int32_t hip_id = 0;     /* > 0: HIP catalog ID, 0: direct EQU(ra, dec) coordinate */
    double ra_deg = 0.0;    /* ICRS/J2000.0 right ascension [0.0, 360.0) */
    double dec_deg = 0.0;   /* ICRS/J2000.0 declination [-90.0, 90.0] */
    Vec3d eq_xyz{};         /* Equatorial unit direction vector */
    Vec3d ecl_xyz{};        /* Ecliptic unit direction vector (M_R2E applied) */
};

struct ConstellationSegment {
    std::string constellation_key;
    ConstellationVertex start;
    ConstellationVertex end;
};

struct ConstellationGroup {
    std::string key;
    std::string label_key;
    std::string abbr;
    double label_ra_deg = 0.0;
    double label_dec_deg = 0.0;
    std::vector<ConstellationSegment> segments;
};

struct AstroCommonsLoadStats {
    size_t constellation_count = 0;
    size_t raw_segment_count = 0;
    size_t loaded_segment_count = 0;
    size_t skipped_duplicate_edges = 0;
    size_t skipped_self_loops = 0;
    size_t skipped_unresolved_segments = 0;
    size_t unresolved_hip_count = 0;
    size_t skipped_invalid_vertices = 0;
};

struct ConstellationDataset {
    std::vector<ConstellationGroup> groups;
    std::vector<ConstellationSegment> segments;
    AstroCommonsLoadStats stats;
};

struct AstroCommonsBundle {
    ConstellationDataset lines;
    ConstellationDataset boundaries;
    bool lines_loaded = false;
    bool boundaries_loaded = false;
};

/* Coordinate conversion helpers (consistent with common/astro/astrometry.h/.cpp) */
Vec3d ra_dec_to_eq_unit(double ra_deg, double dec_deg);
Vec3d eq_to_ecl_unit(const Vec3d& eq);

/* Individual dataset loaders */
bool load_hip_star_csv(
    const std::filesystem::path& csv_path,
    HipStarCatalog& out_catalog,
    std::string& out_error);

bool load_constellation_lines_json(
    const std::filesystem::path& json_path,
    const HipStarCatalog& catalog,
    ConstellationDataset& out_dataset,
    std::string& out_error);

bool load_constellation_boundaries_json(
    const std::filesystem::path& json_path,
    ConstellationDataset& out_dataset,
    std::string& out_error);

/* Resolve directory or file path and load constellation lines + optional boundaries */
bool load_astro_commons_directory(
    const std::filesystem::path& root_or_file,
    AstroCommonsBundle& out_bundle,
    std::string& out_error);

} // namespace mitaka::core
