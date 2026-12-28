/**************************************************************************************************
Mitaka_new — Software RGBA8 Constellation Renderer Implementation (SPEC_v2 Section 2.2 / Phase 2)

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
#include "software_renderer.h"

#include <algorithm>
#include <cmath>

namespace mitaka::core {
namespace {

constexpr double kPi = 3.141592653589793238462643383279502884;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kNearClipZ = 1e-4;
constexpr double kEps = 1e-12;

double wrap_deg_360(double deg)
{
    double wrapped = std::fmod(deg, 360.0);
    if (wrapped < 0.0) {
        wrapped += 360.0;
    }
    if (wrapped >= 360.0) {
        wrapped = 0.0;
    }
    return wrapped;
}

void clear_buffer(uint8_t* rgba, int32_t width, int32_t height, const ColorRgba8& color)
{
    const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height);
    for (size_t i = 0; i < pixel_count; ++i) {
        const size_t offset = i * 4u;
        rgba[offset + 0] = color.r;
        rgba[offset + 1] = color.g;
        rgba[offset + 2] = color.b;
        rgba[offset + 3] = color.a;
    }
}

void blend_pixel(uint8_t* rgba, int32_t width, int32_t height, int32_t x, int32_t y, const ColorRgba8& color)
{
    if (x < 0 || x >= width || y < 0 || y >= height) {
        return;
    }
    const size_t offset = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4u;
    const uint32_t a = static_cast<uint32_t>(color.a);
    const uint32_t inv_a = 255u - a;

    rgba[offset + 0] = static_cast<uint8_t>((static_cast<uint32_t>(color.r) * a + static_cast<uint32_t>(rgba[offset + 0]) * inv_a + 127u) / 255u);
    rgba[offset + 1] = static_cast<uint8_t>((static_cast<uint32_t>(color.g) * a + static_cast<uint32_t>(rgba[offset + 1]) * inv_a + 127u) / 255u);
    rgba[offset + 2] = static_cast<uint8_t>((static_cast<uint32_t>(color.b) * a + static_cast<uint32_t>(rgba[offset + 2]) * inv_a + 127u) / 255u);
    rgba[offset + 3] = 255u;
}

void stamp_brush(uint8_t* rgba, int32_t width, int32_t height, int32_t x, int32_t y, float line_width, const ColorRgba8& color)
{
    if (line_width <= 1.25f) {
        blend_pixel(rgba, width, height, x, y, color);
        return;
    }
    if (line_width <= 2.5f) {
        /* Compact cross brush for ~1.5-2.5px crisp constellation lines */
        blend_pixel(rgba, width, height, x, y, color);
        ColorRgba8 soft = color;
        soft.a = static_cast<uint8_t>(static_cast<uint32_t>(color.a) * 140u / 255u);
        blend_pixel(rgba, width, height, x + 1, y, soft);
        blend_pixel(rgba, width, height, x - 1, y, soft);
        blend_pixel(rgba, width, height, x, y + 1, soft);
        blend_pixel(rgba, width, height, x, y - 1, soft);
        return;
    }
    const int32_t r = static_cast<int32_t>(std::ceil(0.5 * static_cast<double>(line_width)));
    const int32_t r2 = r * r;
    for (int32_t dy = -r; dy <= r; ++dy) {
        for (int32_t dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r2) {
                blend_pixel(rgba, width, height, x + dx, y + dy, color);
            }
        }
    }
}

/* Liang-Barsky 2D segment clipping against [0, max_x] x [0, max_y] */
bool clip_segment_2d(double& x0, double& y0, double& x1, double& y1, double max_x, double max_y)
{
    const double dx = x1 - x0;
    const double dy = y1 - y0;
    double t0 = 0.0;
    double t1 = 1.0;

    auto clip_test = [&](double p, double q) -> bool {
        if (std::fabs(p) < kEps) {
            return q >= 0.0;
        }
        const double r = q / p;
        if (p < 0.0) {
            if (r > t1) {
                return false;
            }
            if (r > t0) {
                t0 = r;
            }
        } else {
            if (r < t0) {
                return false;
            }
            if (r < t1) {
                t1 = r;
            }
        }
        return true;
    };

    if (!clip_test(-dx, x0) ||
        !clip_test(dx, max_x - x0) ||
        !clip_test(-dy, y0) ||
        !clip_test(dy, max_y - y0)) {
        return false;
    }

    const double nx0 = x0 + t0 * dx;
    const double ny0 = y0 + t0 * dy;
    const double nx1 = x0 + t1 * dx;
    const double ny1 = y0 + t1 * dy;
    x0 = nx0;
    y0 = ny0;
    x1 = nx1;
    y1 = ny1;
    return true;
}

/* Bresenham integer line rasterizer with clipping */
void draw_line_2d(
    uint8_t* rgba,
    int32_t width,
    int32_t height,
    double x0,
    double y0,
    double x1,
    double y1,
    float line_width,
    const ColorRgba8& color)
{
    if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1)) {
        return;
    }
    if (width <= 0 || height <= 0) {
        return;
    }

    const double max_x = static_cast<double>(width - 1);
    const double max_y = static_cast<double>(height - 1);
    if (!clip_segment_2d(x0, y0, x1, y1, max_x, max_y)) {
        return;
    }

    int32_t ix0 = static_cast<int32_t>(std::lround(x0));
    int32_t iy0 = static_cast<int32_t>(std::lround(y0));
    const int32_t ix1 = static_cast<int32_t>(std::lround(x1));
    const int32_t iy1 = static_cast<int32_t>(std::lround(y1));

    const int32_t dx = (ix1 >= ix0) ? (ix1 - ix0) : (ix0 - ix1);
    const int32_t sx = (ix0 < ix1) ? 1 : -1;
    const int32_t dy = -((iy1 >= iy0) ? (iy1 - iy0) : (iy0 - iy1));
    const int32_t sy = (iy0 < iy1) ? 1 : -1;
    int32_t err = dx + dy;

    while (true) {
        stamp_brush(rgba, width, height, ix0, iy0, line_width, color);
        if (ix0 == ix1 && iy0 == iy1) {
            break;
        }
        const int32_t e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            ix0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            iy0 += sy;
        }
    }
}

void draw_perspective_segment(
    const PerspectiveCamera& cam,
    const Vec3d& e0,
    const Vec3d& e1,
    uint8_t* rgba,
    float line_width,
    const ColorRgba8& color)
{
    double x0 = vec_dot(e0, cam.right);
    double y0 = vec_dot(e0, cam.up);
    double z0 = vec_dot(e0, cam.forward);

    double x1 = vec_dot(e1, cam.right);
    double y1 = vec_dot(e1, cam.up);
    double z1 = vec_dot(e1, cam.forward);

    const bool v0 = (z0 > kNearClipZ);
    const bool v1 = (z1 > kNearClipZ);
    if (!v0 && !v1) {
        return;
    }

    if (!v0) {
        const double t = (kNearClipZ - z0) / (z1 - z0);
        x0 = x0 + t * (x1 - x0);
        y0 = y0 + t * (y1 - y0);
        z0 = kNearClipZ;
    } else if (!v1) {
        const double t = (kNearClipZ - z1) / (z0 - z1);
        x1 = x1 + t * (x0 - x1);
        y1 = y1 + t * (y0 - y1);
        z1 = kNearClipZ;
    }

    const double w_span = static_cast<double>(cam.width - 1);
    const double h_span = static_cast<double>(cam.height - 1);

    const double ndc_x0 = (x0 / z0) / cam.half_w;
    const double ndc_y0 = (y0 / z0) / cam.half_h;
    const double ndc_x1 = (x1 / z1) / cam.half_w;
    const double ndc_y1 = (y1 / z1) / cam.half_h;

    const double px0 = (0.5 + 0.5 * ndc_x0) * w_span;
    const double py0 = (0.5 - 0.5 * ndc_y0) * h_span;
    const double px1 = (0.5 + 0.5 * ndc_x1) * w_span;
    const double py1 = (0.5 - 0.5 * ndc_y1) * h_span;

    draw_line_2d(rgba, cam.width, cam.height, px0, py0, px1, py1, line_width, color);
}

double dome_theta_of_enu(const DomeCamera& dome, const Vec3d& enu)
{
    const double dx = vec_dot(enu, dome.right);
    const double dy = vec_dot(enu, dome.top);
    const double dz = vec_dot(enu, dome.axis);
    const double rho = std::hypot(dx, dy);
    return std::atan2(rho, dz);
}

Vec3d bisect_dome_boundary(const DomeCamera& dome, const Vec3d& inside, const Vec3d& outside)
{
    Vec3d lo = inside;
    Vec3d hi = outside;
    for (int iter = 0; iter < 12; ++iter) {
        const Vec3d mid = vec_normalize(Vec3d{
            0.5 * (lo.x + hi.x),
            0.5 * (lo.y + hi.y),
            0.5 * (lo.z + hi.z)
        });
        if (dome_theta_of_enu(dome, mid) <= dome.theta_max_rad) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return lo;
}

void draw_dome_segment(
    const DomeCamera& dome,
    const Vec3d& e0,
    const Vec3d& e1,
    uint8_t* rgba,
    float line_width,
    const ColorRgba8& color)
{
    const double th0 = dome_theta_of_enu(dome, e0);
    const double th1 = dome_theta_of_enu(dome, e1);
    const bool in0 = (th0 <= dome.theta_max_rad + 1e-9);
    const bool in1 = (th1 <= dome.theta_max_rad + 1e-9);

    if (!in0 && !in1) {
        return;
    }

    Vec3d a = e0;
    Vec3d b = e1;
    if (!in0) {
        a = bisect_dome_boundary(dome, e1, e0);
    } else if (!in1) {
        b = bisect_dome_boundary(dome, e0, e1);
    }

    const ProjectedPoint p0 = project_dome_fisheye_enu(dome, a);
    const ProjectedPoint p1 = project_dome_fisheye_enu(dome, b);
    if (!p0.visible || !p1.visible) {
        return;
    }

    draw_line_2d(rgba, dome.width, dome.height, p0.px, p0.py, p1.px, p1.py, line_width, color);
}

void draw_polylines(
    const RenderParams& params,
    const Mat3d& eq_to_horiz,
    const PerspectiveCamera& persp_cam,
    const DomeCamera& dome_cam,
    const std::vector<TessellatedPolyline>& polylines,
    uint8_t* rgba,
    int32_t width,
    int32_t height,
    float line_width,
    const ColorRgba8& color)
{
    (void)width;
    (void)height;

    const bool is_dome = (params.projection_mode == MTK_PROJ_DOME_FISHEYE);
    for (const auto& poly : polylines) {
        if (poly.eq_points.size() < 2u) {
            continue;
        }
        Vec3d prev = mat3_mul_vec(eq_to_horiz, poly.eq_points[0]);
        for (size_t i = 1; i < poly.eq_points.size(); ++i) {
            const Vec3d curr = mat3_mul_vec(eq_to_horiz, poly.eq_points[i]);
            if (is_dome) {
                draw_dome_segment(dome_cam, prev, curr, rgba, line_width, color);
            } else {
                draw_perspective_segment(persp_cam, prev, curr, rgba, line_width, color);
            }
            prev = curr;
        }
    }
}

void draw_pointer_crosshair(
    const RenderParams& params,
    const RenderStyle& style,
    uint8_t* rgba,
    int32_t width,
    int32_t height)
{
    if (params.pointer_visible == 0u || width <= 0 || height <= 0) {
        return;
    }
    const double cx = (0.5 + 0.5 * params.pointer_norm_x) * static_cast<double>(width - 1);
    const double cy = (0.5 - 0.5 * params.pointer_norm_y) * static_cast<double>(height - 1);
    const double arm = (std::max)(4.0, static_cast<double>((std::min)(width, height)) * 0.015);
    draw_line_2d(rgba, width, height, cx - arm, cy, cx + arm, cy, 1.5f, style.pointer_color);
    draw_line_2d(rgba, width, height, cx, cy - arm, cx, cy + arm, 1.5f, style.pointer_color);
}

} // namespace

double compute_gmst_deg(double jd_utc)
{
    const double d = jd_utc - 2451545.0;
    return wrap_deg_360(280.46061837 + 360.98564736629 * d);
}

double compute_lst_deg(double jd_utc, double observer_lon_deg)
{
    return wrap_deg_360(compute_gmst_deg(jd_utc) + observer_lon_deg);
}

Mat3d make_eq_to_horiz_matrix(double jd_utc, double lat_deg, double lon_deg)
{
    const double th = compute_lst_deg(jd_utc, lon_deg) * kDegToRad;
    const double ph = lat_deg * kDegToRad;
    const double sin_th = std::sin(th);
    const double cos_th = std::cos(th);
    const double sin_ph = std::sin(ph);
    const double cos_ph = std::cos(ph);

    Mat3d mat{};
    /* Row 0: East */
    mat.m[0][0] = -sin_th;
    mat.m[0][1] =  cos_th;
    mat.m[0][2] =  0.0;
    /* Row 1: North */
    mat.m[1][0] = -sin_ph * cos_th;
    mat.m[1][1] = -sin_ph * sin_th;
    mat.m[1][2] =  cos_ph;
    /* Row 2: Up */
    mat.m[2][0] =  cos_ph * cos_th;
    mat.m[2][1] =  cos_ph * sin_th;
    mat.m[2][2] =  sin_ph;
    return mat;
}

Vec3d mat3_mul_vec(const Mat3d& mat, const Vec3d& v)
{
    return Vec3d{
        mat.m[0][0] * v.x + mat.m[0][1] * v.y + mat.m[0][2] * v.z,
        mat.m[1][0] * v.x + mat.m[1][1] * v.y + mat.m[1][2] * v.z,
        mat.m[2][0] * v.x + mat.m[2][1] * v.y + mat.m[2][2] * v.z
    };
}

Vec3d az_alt_to_enu(double az_deg, double alt_deg)
{
    const double az = az_deg * kDegToRad;
    const double alt = alt_deg * kDegToRad;
    const double cos_alt = std::cos(alt);
    return Vec3d{
        cos_alt * std::sin(az),
        cos_alt * std::cos(az),
        std::sin(alt)
    };
}

PerspectiveCamera make_perspective_camera(
    double az_deg,
    double alt_deg,
    double fov_deg,
    int32_t width,
    int32_t height)
{
    const double az = az_deg * kDegToRad;
    const double alt = alt_deg * kDegToRad;
    const double sin_az = std::sin(az);
    const double cos_az = std::cos(az);
    const double sin_alt = std::sin(alt);
    const double cos_alt = std::cos(alt);

    PerspectiveCamera cam{};
    cam.forward = Vec3d{cos_alt * sin_az, cos_alt * cos_az, sin_alt};
    /* Singularity-free at Zenith / Nadir */
    cam.right   = Vec3d{cos_az, -sin_az, 0.0};
    cam.up      = Vec3d{-sin_alt * sin_az, -sin_alt * cos_az, cos_alt};

    const double clamped_fov = std::clamp(fov_deg, 1.0, 179.0);
    cam.half_h = std::tan(0.5 * clamped_fov * kDegToRad);
    const double aspect = (height > 0) ? (static_cast<double>(width) / static_cast<double>(height)) : 1.0;
    cam.half_w = cam.half_h * aspect;
    cam.width = width;
    cam.height = height;
    return cam;
}

ProjectedPoint project_perspective_enu(const PerspectiveCamera& cam, const Vec3d& enu)
{
    ProjectedPoint out{};
    const double cx = vec_dot(enu, cam.right);
    const double cy = vec_dot(enu, cam.up);
    const double cz = vec_dot(enu, cam.forward);

    if (cz <= kNearClipZ || cam.width <= 0 || cam.height <= 0) {
        out.visible = false;
        return out;
    }

    const double ndc_x = (cx / cz) / cam.half_w;
    const double ndc_y = (cy / cz) / cam.half_h;
    out.px = (0.5 + 0.5 * ndc_x) * static_cast<double>(cam.width - 1);
    out.py = (0.5 - 0.5 * ndc_y) * static_cast<double>(cam.height - 1);
    out.visible = true;
    return out;
}

DomeCamera make_dome_camera(const MtkDomeConfig& cfg, int32_t width, int32_t height)
{
    const double tilt = cfg.tilt_deg * kDegToRad;
    const double sin_t = std::sin(tilt);
    const double cos_t = std::cos(tilt);

    DomeCamera dome{};
    /* Looking up facing South: West on right, East on left, North at top when tilt=0 */
    dome.right = Vec3d{-1.0, 0.0, 0.0};
    dome.top   = Vec3d{ 0.0,  cos_t, sin_t};
    dome.axis  = Vec3d{ 0.0, -sin_t, cos_t};

    const double clamped_fov = std::clamp(cfg.fov_deg, 1.0, 360.0);
    dome.theta_max_rad = 0.5 * clamped_fov * kDegToRad;
    dome.center_x = cfg.center_x;
    dome.center_y = cfg.center_y;
    dome.cx_px = 0.5 * static_cast<double>(width - 1);
    dome.cy_px = 0.5 * static_cast<double>(height - 1);
    dome.radius_px = 0.5 * static_cast<double>((std::min)(width, height) - 1);
    dome.width = width;
    dome.height = height;
    return dome;
}

ProjectedPoint project_dome_fisheye_enu(const DomeCamera& dome, const Vec3d& enu)
{
    ProjectedPoint out{};
    if (dome.width <= 0 || dome.height <= 0 || dome.theta_max_rad <= kEps) {
        out.visible = false;
        return out;
    }

    const double dx = vec_dot(enu, dome.right);
    const double dy = vec_dot(enu, dome.top);
    const double dz = vec_dot(enu, dome.axis);
    const double rho = std::hypot(dx, dy);
    const double theta = std::atan2(rho, dz);

    if (theta > dome.theta_max_rad + 1e-9) {
        out.visible = false;
        return out;
    }

    const double r = theta / dome.theta_max_rad;
    const double nx = (rho > kEps) ? r * (dx / rho) : 0.0;
    const double ny = (rho > kEps) ? r * (dy / rho) : 0.0;

    out.px = dome.cx_px + (nx + dome.center_x) * dome.radius_px;
    out.py = dome.cy_px - (ny + dome.center_y) * dome.radius_px;
    out.visible = true;
    return out;
}

void render_constellations_rgba8(
    const RenderParams& params,
    const RenderStyle& style,
    const std::vector<TessellatedPolyline>* lines,
    const std::vector<TessellatedPolyline>* bounds,
    uint8_t* out_rgba,
    int32_t width,
    int32_t height)
{
    if (out_rgba == nullptr || width <= 0 || height <= 0) {
        return;
    }

    clear_buffer(out_rgba, width, height, style.background);

    const bool draw_bounds = (params.layer_flags.constellation_bounds != 0u && bounds != nullptr && !bounds->empty());
    const bool draw_lines = (params.layer_flags.constellation_lines != 0u && lines != nullptr && !lines->empty());
    if (!draw_bounds && !draw_lines && params.pointer_visible == 0u) {
        return;
    }

    const Mat3d eq_to_horiz = make_eq_to_horiz_matrix(
        params.jd_utc, params.observer_lat_deg, params.observer_lon_deg);
    const PerspectiveCamera persp_cam = make_perspective_camera(
        params.camera_az_deg, params.camera_alt_deg, params.camera_fov_deg, width, height);
    const DomeCamera dome_cam = make_dome_camera(params.dome_config, width, height);

    if (draw_bounds) {
        draw_polylines(
            params, eq_to_horiz, persp_cam, dome_cam,
            *bounds, out_rgba, width, height,
            style.constellation_bound_width, style.constellation_bound);
    }

    if (draw_lines) {
        draw_polylines(
            params, eq_to_horiz, persp_cam, dome_cam,
            *lines, out_rgba, width, height,
            style.constellation_line_width, style.constellation_line);
    }

    if (params.pointer_visible != 0u) {
        draw_pointer_crosshair(params, style, out_rgba, width, height);
    }
}

} // namespace mitaka::core
