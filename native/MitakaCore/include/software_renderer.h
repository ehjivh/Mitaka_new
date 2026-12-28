/**************************************************************************************************
Mitaka_new — Software RGBA8 Constellation Renderer (SPEC_v2 Section 2.2 / Phase 2)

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

#include "mitaka_c_api.h"
#include "slerp_constellation.h"

#include <cstdint>
#include <vector>

namespace mitaka::core {

struct ColorRgba8 {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;
};

struct RenderStyle {
    ColorRgba8 background           = {  5,   9,  18, 255 };
    ColorRgba8 constellation_line   = { 90, 175, 255, 255 };
    ColorRgba8 constellation_bound  = { 85, 115, 150, 170 };
    ColorRgba8 pointer_color        = {255,  80,  80, 255 };
    float constellation_line_width  = 1.5f;
    float constellation_bound_width = 1.0f;
};

struct Mat3d {
    /* Row-major 3x3 matrix */
    double m[3][3] = {
        {1.0, 0.0, 0.0},
        {0.0, 1.0, 0.0},
        {0.0, 0.0, 1.0}
    };
};

struct ProjectedPoint {
    double px = 0.0;
    double py = 0.0;
    bool visible = false;
};

struct PerspectiveCamera {
    Vec3d forward{};
    Vec3d right{};
    Vec3d up{};
    double half_w = 1.0;
    double half_h = 1.0;
    int32_t width = 1;
    int32_t height = 1;
};

struct DomeCamera {
    Vec3d right{};
    Vec3d top{};
    Vec3d axis{};
    double theta_max_rad = 1.5707963267948966;
    double center_x = 0.0;
    double center_y = 0.0;
    double cx_px = 0.0;
    double cy_px = 0.0;
    double radius_px = 0.0;
    int32_t width = 1;
    int32_t height = 1;
};

struct RenderParams {
    MtkProjectionMode projection_mode = MTK_PROJ_PERSPECTIVE;
    MtkDomeConfig dome_config{};
    MtkLayerFlags layer_flags{};
    double observer_lat_deg = 35.6725;
    double observer_lon_deg = 139.54125;
    double jd_utc = 2451545.0;
    double camera_az_deg = 180.0;
    double camera_alt_deg = 30.0;
    double camera_fov_deg = 60.0;
    uint8_t pointer_visible = 0u;
    double pointer_norm_x = 0.0;
    double pointer_norm_y = 0.0;
};

/* Astronomical coordinate math (exposed for unit tests) */
double compute_gmst_deg(double jd_utc);
double compute_lst_deg(double jd_utc, double observer_lon_deg);
Mat3d make_eq_to_horiz_matrix(double jd_utc, double lat_deg, double lon_deg);
Vec3d mat3_mul_vec(const Mat3d& mat, const Vec3d& v);
Vec3d az_alt_to_enu(double az_deg, double alt_deg);

/* Projection helpers (exposed for unit tests) */
PerspectiveCamera make_perspective_camera(
    double az_deg,
    double alt_deg,
    double fov_deg,
    int32_t width,
    int32_t height);

ProjectedPoint project_perspective_enu(const PerspectiveCamera& cam, const Vec3d& enu);

DomeCamera make_dome_camera(const MtkDomeConfig& cfg, int32_t width, int32_t height);

ProjectedPoint project_dome_fisheye_enu(const DomeCamera& dome, const Vec3d& enu);

/* Render tessellated constellation lines and boundaries into RGBA8 buffer */
void render_constellations_rgba8(
    const RenderParams& params,
    const RenderStyle& style,
    const std::vector<TessellatedPolyline>* lines,
    const std::vector<TessellatedPolyline>* bounds,
    uint8_t* out_rgba,
    int32_t width,
    int32_t height);

} // namespace mitaka::core
