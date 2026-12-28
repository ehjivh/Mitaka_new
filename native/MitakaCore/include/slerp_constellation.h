/**************************************************************************************************
Mitaka_new — Spherical SLERP Adaptive Subdivision (SPEC_v2 Section 2.2)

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

#include "astro_commons_loader.h"
#include "mitaka_c_api.h"

#include <cstddef>
#include <vector>

namespace mitaka::core {

/* Adaptive subdivision defaults from docs/astro-commons-mapping.md Section 3.2 */
constexpr double kPerspectiveStepDeg     = 4.0;
constexpr double kWidePerspectiveStepDeg = 2.0;
constexpr double kDomeStepDeg            = 2.0;
constexpr double kZeroAngleEpsRad        = 1e-6;
constexpr double kSmallAngleNlerpRad     = 0.01;
constexpr double kAntipodalDeg           = 179.9;

enum class SlerpStatus {
    Ok,
    Degenerate,
    Antipodal
};

struct TessellatedPolyline {
    std::vector<Vec3d> eq_points;
};

struct TessellationStats {
    size_t input_segments = 0;
    size_t output_polylines = 0;
    size_t output_subsegments = 0;
    size_t skipped_degenerate = 0;
    size_t skipped_antipodal = 0;
};

/* Vector helpers */
double vec_dot(const Vec3d& a, const Vec3d& b);
Vec3d vec_cross(const Vec3d& a, const Vec3d& b);
double vec_length(const Vec3d& v);
Vec3d vec_normalize(const Vec3d& v);
double spherical_angle_rad(const Vec3d& u0, const Vec3d& u1);

/* Recommended step angle for projection mode and perspective FOV */
double recommended_max_step_deg(MtkProjectionMode mode, double perspective_fov_deg);

/* Subdivide a great-circle arc between unit vectors u0 and u1 */
SlerpStatus subdivide_slerp_arc(
    const Vec3d& u0,
    const Vec3d& u1,
    double max_step_deg,
    std::vector<Vec3d>& out_points);

/* Tessellate all segments in a normalized constellation dataset (equatorial unit vectors) */
TessellationStats tessellate_dataset(
    const ConstellationDataset& dataset,
    double max_step_deg,
    std::vector<TessellatedPolyline>& out_polylines);

} // namespace mitaka::core
