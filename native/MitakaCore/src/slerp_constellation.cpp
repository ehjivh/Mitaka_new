/**************************************************************************************************
Mitaka_new — Spherical SLERP Adaptive Subdivision Implementation (SPEC_v2 Section 2.2)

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
#include "slerp_constellation.h"

#include <algorithm>
#include <cmath>

namespace mitaka::core {
namespace {

constexpr double kPi = 3.141592653589793238462643383279502884;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kNormEps = 1e-12;

} // namespace

double vec_dot(const Vec3d& a, const Vec3d& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3d vec_cross(const Vec3d& a, const Vec3d& b)
{
    return Vec3d{
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

double vec_length(const Vec3d& v)
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

Vec3d vec_normalize(const Vec3d& v)
{
    const double len = vec_length(v);
    if (len < kNormEps) {
        return Vec3d{0.0, 0.0, 0.0};
    }
    const double inv = 1.0 / len;
    return Vec3d{v.x * inv, v.y * inv, v.z * inv};
}

double spherical_angle_rad(const Vec3d& u0, const Vec3d& u1)
{
    const Vec3d a = vec_normalize(u0);
    const Vec3d b = vec_normalize(u1);
    if (vec_length(a) < kNormEps || vec_length(b) < kNormEps) {
        return 0.0;
    }
    const double c = std::clamp(vec_dot(a, b), -1.0, 1.0);
    return std::acos(c);
}

double recommended_max_step_deg(MtkProjectionMode mode, double perspective_fov_deg)
{
    switch (mode) {
        case MTK_PROJ_DOME_FISHEYE:
        case MTK_PROJ_DOME_WARPED:
            return kDomeStepDeg;
        case MTK_PROJ_PERSPECTIVE:
        default:
            return (perspective_fov_deg >= 100.0) ? kWidePerspectiveStepDeg : kPerspectiveStepDeg;
    }
}

SlerpStatus subdivide_slerp_arc(
    const Vec3d& u0,
    const Vec3d& u1,
    double max_step_deg,
    std::vector<Vec3d>& out_points)
{
    out_points.clear();

    const double len0 = vec_length(u0);
    const double len1 = vec_length(u1);
    if (!std::isfinite(len0) || !std::isfinite(len1) || len0 < kNormEps || len1 < kNormEps) {
        return SlerpStatus::Degenerate;
    }

    const Vec3d a{u0.x / len0, u0.y / len0, u0.z / len0};
    const Vec3d b{u1.x / len1, u1.y / len1, u1.z / len1};

    const double c = std::clamp(vec_dot(a, b), -1.0, 1.0);
    const double omega = std::acos(c);

    if (omega < kZeroAngleEpsRad) {
        return SlerpStatus::Degenerate;
    }
    if (omega >= kAntipodalDeg * kDegToRad) {
        return SlerpStatus::Antipodal;
    }

    const double effective_step_deg = (std::isfinite(max_step_deg) && max_step_deg > 0.0)
        ? max_step_deg
        : kDomeStepDeg;
    const double max_step_rad = effective_step_deg * kDegToRad;
    const int n = (std::max)(1, static_cast<int>(std::ceil(omega / max_step_rad)));

    out_points.resize(static_cast<size_t>(n) + 1u);
    out_points[0] = a;
    out_points[static_cast<size_t>(n)] = b;

    if (n > 1) {
        const bool use_nlerp = (omega < kSmallAngleNlerpRad);
        const double sin_omega = use_nlerp ? 1.0 : std::sin(omega);

        for (int k = 1; k < n; ++k) {
            const double t = static_cast<double>(k) / static_cast<double>(n);
            double w0 = 0.0;
            double w1 = 0.0;
            if (use_nlerp) {
                w0 = 1.0 - t;
                w1 = t;
            } else {
                w0 = std::sin((1.0 - t) * omega) / sin_omega;
                w1 = std::sin(t * omega) / sin_omega;
            }
            const Vec3d p{
                w0 * a.x + w1 * b.x,
                w0 * a.y + w1 * b.y,
                w0 * a.z + w1 * b.z
            };
            out_points[static_cast<size_t>(k)] = vec_normalize(p);
        }
    }

    return SlerpStatus::Ok;
}

TessellationStats tessellate_dataset(
    const ConstellationDataset& dataset,
    double max_step_deg,
    std::vector<TessellatedPolyline>& out_polylines)
{
    out_polylines.clear();
    out_polylines.reserve(dataset.segments.size());

    TessellationStats stats{};
    stats.input_segments = dataset.segments.size();

    for (const auto& seg : dataset.segments) {
        TessellatedPolyline poly;
        const SlerpStatus status = subdivide_slerp_arc(
            seg.start.eq_xyz,
            seg.end.eq_xyz,
            max_step_deg,
            poly.eq_points);

        if (status == SlerpStatus::Ok && poly.eq_points.size() >= 2u) {
            stats.output_subsegments += poly.eq_points.size() - 1u;
            ++stats.output_polylines;
            out_polylines.push_back(std::move(poly));
        } else if (status == SlerpStatus::Antipodal) {
            ++stats.skipped_antipodal;
        } else {
            ++stats.skipped_degenerate;
        }
    }

    return stats;
}

} // namespace mitaka::core
