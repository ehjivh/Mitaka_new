/**************************************************************************************************
Mitaka_new — Phase 2 Unit Tests: Astro_Commons Loader, SLERP Subdivision, Projection & Renderer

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
#include "astro_commons_loader.h"
#include "mitaka_c_api.h"
#include "slerp_constellation.h"
#include "software_renderer.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifndef MITAKA_ASTRO_COMMONS_DIR
#define MITAKA_ASTRO_COMMONS_DIR "./external/Astro_Commons"
#endif

namespace {

constexpr double kPi = 3.141592653589793238462643383279502884;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

int g_failures = 0;

void check(bool cond, const char* expr, int line)
{
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << '\n';
        ++g_failures;
    }
}

bool near(double a, double b, double eps = 1e-6)
{
    return std::fabs(a - b) <= eps;
}

size_t count_non_bg(const std::vector<uint8_t>& rgba, uint8_t r, uint8_t g, uint8_t b)
{
    size_t count = 0;
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        if (rgba[i] != r || rgba[i + 1] != g || rgba[i + 2] != b) {
            ++count;
        }
    }
    return count;
}

#define CHECK(expr) check((expr), #expr, __LINE__)

using namespace mitaka::core;

void test_loader()
{
    const std::filesystem::path root(MITAKA_ASTRO_COMMONS_DIR);
    const auto hip_csv = root / "hip" / "hip_constellation_line_star.csv";
    const auto std_json = root / "mitaka" / "constellation_lines.json";
    const auto ja_json = root / "mitaka" / "constellation_lines_ja.json";
    const auto bnd_json = root / "mitaka" / "constellation_boundaries.json";

    HipStarCatalog catalog;
    std::string err;
    CHECK(load_hip_star_csv(hip_csv, catalog, err));
    CHECK(err.empty());
    CHECK(catalog.size() == 690u);

    /* 1. Standard constellation lines */
    ConstellationDataset std_ds;
    CHECK(load_constellation_lines_json(std_json, catalog, std_ds, err));
    CHECK(std_ds.stats.constellation_count == 88u);
    CHECK(std_ds.stats.raw_segment_count == 673u);
    CHECK(std_ds.stats.loaded_segment_count == 672u);
    CHECK(std_ds.stats.skipped_duplicate_edges == 1u);
    CHECK(std_ds.stats.skipped_self_loops == 0u);
    CHECK(std_ds.stats.skipped_unresolved_segments == 0u);
    CHECK(std_ds.stats.unresolved_hip_count == 0u);
    CHECK(std_ds.stats.skipped_invalid_vertices == 0u);
    CHECK(std_ds.segments.size() == 672u);
    CHECK(std_ds.groups.size() == 88u);

    /* 2. Japanese constellation lines */
    ConstellationDataset ja_ds;
    CHECK(load_constellation_lines_json(ja_json, catalog, ja_ds, err));
    CHECK(ja_ds.stats.constellation_count == 88u);
    CHECK(ja_ds.stats.raw_segment_count == 772u);
    CHECK(ja_ds.stats.loaded_segment_count == 487u);
    CHECK(ja_ds.stats.skipped_duplicate_edges == 1u);
    CHECK(ja_ds.stats.skipped_self_loops == 3u);
    CHECK(ja_ds.stats.unresolved_hip_count == 196u);
    CHECK(ja_ds.stats.skipped_unresolved_segments == 281u);
    CHECK(ja_ds.stats.skipped_invalid_vertices == 0u);

    /* 3. Constellation boundaries */
    ConstellationDataset bnd_ds;
    CHECK(load_constellation_boundaries_json(bnd_json, bnd_ds, err));
    CHECK(bnd_ds.stats.constellation_count == 88u);
    CHECK(bnd_ds.stats.raw_segment_count == 13238u);
    CHECK(bnd_ds.stats.loaded_segment_count == 13238u);
    CHECK(bnd_ds.stats.skipped_duplicate_edges == 0u);
    CHECK(bnd_ds.stats.skipped_self_loops == 0u);

    /* 4. Directory bundle loader */
    AstroCommonsBundle bundle;
    CHECK(load_astro_commons_directory(root, bundle, err));
    CHECK(bundle.lines_loaded);
    CHECK(bundle.boundaries_loaded);
    CHECK(bundle.lines.stats.loaded_segment_count == 672u);
    CHECK(bundle.boundaries.stats.loaded_segment_count == 13238u);

    /* 5. Error handling: missing file, truncated JSON, wrong root key */
    ConstellationDataset bad_ds;
    CHECK(!load_constellation_lines_json(root / "mitaka" / "does_not_exist.json", catalog, bad_ds, err));
    CHECK(!err.empty());

    const auto tmp_dir = std::filesystem::temp_directory_path() / "mitaka_loader_error_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
    std::filesystem::create_directories(tmp_dir, ec);

    const auto trunc_path = tmp_dir / "truncated.json";
    {
        std::ofstream ofs(trunc_path);
        ofs << "{\"ConstellationLines\": [{\"Key\": \"CNST_Ori\"";
    }
    CHECK(!load_constellation_lines_json(trunc_path, catalog, bad_ds, err));
    CHECK(!err.empty());

    const auto wrong_key_path = tmp_dir / "wrong_key.json";
    {
        std::ofstream ofs(wrong_key_path);
        ofs << "{\"WrongRoot\": []}";
    }
    CHECK(!load_constellation_lines_json(wrong_key_path, catalog, bad_ds, err));
    CHECK(!err.empty());

    std::filesystem::remove_all(tmp_dir, ec);
}

void test_slerp()
{
    CHECK(near(recommended_max_step_deg(MTK_PROJ_PERSPECTIVE, 60.0), kPerspectiveStepDeg));
    CHECK(near(recommended_max_step_deg(MTK_PROJ_PERSPECTIVE, 110.0), kWidePerspectiveStepDeg));
    CHECK(near(recommended_max_step_deg(MTK_PROJ_DOME_FISHEYE, 60.0), kDomeStepDeg));

    /* 1. Normal arc: endpoint match, uniform spherical distance, unit norm, coplanarity */
    const Vec3d u0 = ra_dec_to_eq_unit(10.0, 0.0);
    const Vec3d u1 = ra_dec_to_eq_unit(30.0, 15.0);
    std::vector<Vec3d> pts;
    CHECK(subdivide_slerp_arc(u0, u1, 2.0, pts) == SlerpStatus::Ok);
    CHECK(pts.size() >= 3u);
    CHECK(near(pts.front().x, u0.x, 1e-12) && near(pts.front().y, u0.y, 1e-12) && near(pts.front().z, u0.z, 1e-12));
    CHECK(near(pts.back().x, u1.x, 1e-12) && near(pts.back().y, u1.y, 1e-12) && near(pts.back().z, u1.z, 1e-12));

    const double total_omega = spherical_angle_rad(u0, u1);
    const Vec3d normal = vec_normalize(vec_cross(u0, u1));
    double sum_omega = 0.0;
    const double expected_step = total_omega / static_cast<double>(pts.size() - 1u);
    for (size_t i = 0; i < pts.size(); ++i) {
        CHECK(near(vec_length(pts[i]), 1.0, 1e-11));
        CHECK(std::fabs(vec_dot(pts[i], normal)) < 1e-11);
        if (i > 0) {
            const double step_angle = spherical_angle_rad(pts[i - 1], pts[i]);
            CHECK(step_angle <= 2.0 * kDegToRad + 1e-9);
            CHECK(near(step_angle, expected_step, 1e-9));
            sum_omega += step_angle;
        }
    }
    CHECK(near(sum_omega, total_omega, 1e-9));

    /* 2. RA 0h/24h seam crossing: 358.5 -> 1.8 must cross through ~0 deg */
    const Vec3d s0 = ra_dec_to_eq_unit(358.5, 20.0);
    const Vec3d s1 = ra_dec_to_eq_unit(1.8, 22.0);
    CHECK(subdivide_slerp_arc(s0, s1, 1.0, pts) == SlerpStatus::Ok);
    const double seam_deg = spherical_angle_rad(s0, s1) * kRadToDeg;
    CHECK(seam_deg > 3.0 && seam_deg < 4.5);
    const Vec3d mid = pts[pts.size() / 2];
    double mid_ra_deg = std::atan2(mid.y, mid.x) * kRadToDeg;
    if (mid_ra_deg < 0.0) {
        mid_ra_deg += 360.0;
    }
    CHECK(mid_ra_deg < 5.0 || mid_ra_deg > 355.0);

    /* 3. Small-angle NLERP (< 0.01 rad) */
    const Vec3d n0 = ra_dec_to_eq_unit(120.0, 30.0);
    const Vec3d n1 = ra_dec_to_eq_unit(120.2, 30.1);
    const double small_omega = spherical_angle_rad(n0, n1);
    CHECK(small_omega > kZeroAngleEpsRad && small_omega < kSmallAngleNlerpRad);
    CHECK(subdivide_slerp_arc(n0, n1, 0.05, pts) == SlerpStatus::Ok);
    CHECK(pts.size() >= 3u);
    for (const auto& p : pts) {
        CHECK(near(vec_length(p), 1.0, 1e-11));
    }

    /* 4. Near-pole arc */
    const Vec3d p0 = ra_dec_to_eq_unit(0.0, 89.5);
    const Vec3d p1 = ra_dec_to_eq_unit(180.0, 89.5);
    CHECK(subdivide_slerp_arc(p0, p1, 0.25, pts) == SlerpStatus::Ok);
    CHECK(near(spherical_angle_rad(p0, p1) * kRadToDeg, 1.0, 1e-6));

    /* 5. Degenerate & antipodal guards */
    const Vec3d d0 = ra_dec_to_eq_unit(45.0, 10.0);
    const Vec3d d1 = ra_dec_to_eq_unit(45.0, 10.0);
    CHECK(subdivide_slerp_arc(d0, d1, 2.0, pts) == SlerpStatus::Degenerate);
    CHECK(subdivide_slerp_arc(Vec3d{0.0, 0.0, 0.0}, d0, 2.0, pts) == SlerpStatus::Degenerate);

    const Vec3d a0 = Vec3d{1.0, 0.0, 0.0};
    const Vec3d a1 = Vec3d{-1.0, 0.0, 0.0};
    CHECK(subdivide_slerp_arc(a0, a1, 2.0, pts) == SlerpStatus::Antipodal);

    const double near_anti = 179.95 * kDegToRad;
    const Vec3d a2 = Vec3d{std::cos(near_anti), std::sin(near_anti), 0.0};
    CHECK(subdivide_slerp_arc(a0, a2, 2.0, pts) == SlerpStatus::Antipodal);
}

void test_projections()
{
    /* Perspective: 400x400, Az=180 (South), Alt=30, FOV=60 */
    const PerspectiveCamera pcam = make_perspective_camera(180.0, 30.0, 60.0, 400, 400);
    const ProjectedPoint pc = project_perspective_enu(pcam, az_alt_to_enu(180.0, 30.0));
    CHECK(pc.visible && near(pc.px, 199.5, 1e-4) && near(pc.py, 199.5, 1e-4));

    const ProjectedPoint ptop = project_perspective_enu(pcam, az_alt_to_enu(180.0, 60.0));
    CHECK(ptop.visible && near(ptop.px, 199.5, 1e-4) && near(ptop.py, 0.0, 1e-4));

    const ProjectedPoint pbot = project_perspective_enu(pcam, az_alt_to_enu(180.0, 0.0));
    CHECK(pbot.visible && near(pbot.px, 199.5, 1e-4) && near(pbot.py, 399.0, 1e-4));

    const ProjectedPoint pbehind = project_perspective_enu(pcam, az_alt_to_enu(0.0, -30.0));
    CHECK(!pbehind.visible);

    /* Zenith singularity-free check */
    const PerspectiveCamera zcam = make_perspective_camera(180.0, 90.0, 60.0, 400, 400);
    const ProjectedPoint pz = project_perspective_enu(zcam, az_alt_to_enu(0.0, 90.0));
    CHECK(pz.visible && std::isfinite(pz.px) && std::isfinite(pz.py));
    CHECK(near(pz.px, 199.5, 1e-4) && near(pz.py, 199.5, 1e-4));

    /* Dome Fisheye: 401x401, fov=180, tilt=0, center=(0,0) */
    MtkDomeConfig cfg{180.0, 0.0, 0.0, 0.0, 401, 401};
    const DomeCamera dcam = make_dome_camera(cfg, 401, 401);

    const ProjectedPoint dz = project_dome_fisheye_enu(dcam, az_alt_to_enu(0.0, 90.0));
    CHECK(dz.visible && near(dz.px, 200.0, 1e-4) && near(dz.py, 200.0, 1e-4));

    const ProjectedPoint dn = project_dome_fisheye_enu(dcam, az_alt_to_enu(0.0, 0.0));
    CHECK(dn.visible && near(dn.px, 200.0, 1e-4) && near(dn.py, 0.0, 1e-4));

    const ProjectedPoint ds = project_dome_fisheye_enu(dcam, az_alt_to_enu(180.0, 0.0));
    CHECK(ds.visible && near(ds.px, 200.0, 1e-4) && near(ds.py, 400.0, 1e-4));

    const ProjectedPoint dw = project_dome_fisheye_enu(dcam, az_alt_to_enu(270.0, 0.0));
    CHECK(dw.visible && near(dw.px, 400.0, 1e-4) && near(dw.py, 200.0, 1e-4));

    const ProjectedPoint de = project_dome_fisheye_enu(dcam, az_alt_to_enu(90.0, 0.0));
    CHECK(de.visible && near(de.px, 0.0, 1e-4) && near(de.py, 200.0, 1e-4));

    const ProjectedPoint ds45 = project_dome_fisheye_enu(dcam, az_alt_to_enu(180.0, 45.0));
    CHECK(ds45.visible && near(ds45.px, 200.0, 1e-4) && near(ds45.py, 300.0, 1e-4));

    /* Tilt = 30 deg -> (Az=180, Alt=60) maps to dome center */
    MtkDomeConfig tilted_cfg{180.0, 30.0, 0.0, 0.0, 401, 401};
    const DomeCamera tilted_cam = make_dome_camera(tilted_cfg, 401, 401);
    const ProjectedPoint ptilt = project_dome_fisheye_enu(tilted_cam, az_alt_to_enu(180.0, 60.0));
    CHECK(ptilt.visible && near(ptilt.px, 200.0, 1e-4) && near(ptilt.py, 200.0, 1e-4));

    /* FOV = 210 deg -> horizon maps to radius (90/105) * 200 */
    MtkDomeConfig wide_cfg{210.0, 0.0, 0.0, 0.0, 401, 401};
    const DomeCamera wide_cam = make_dome_camera(wide_cfg, 401, 401);
    const ProjectedPoint pwide = project_dome_fisheye_enu(wide_cam, az_alt_to_enu(180.0, 0.0));
    CHECK(pwide.visible && near(pwide.px, 200.0, 1e-4));
    CHECK(near(pwide.py, 200.0 + (90.0 / 105.0) * 200.0, 1e-4));

    /* Center offset = (0.25, -0.5) -> Zenith shifts by (+0.25*R, +0.5*R) */
    MtkDomeConfig off_cfg{180.0, 0.0, 0.25, -0.5, 401, 401};
    const DomeCamera off_cam = make_dome_camera(off_cfg, 401, 401);
    const ProjectedPoint poff = project_dome_fisheye_enu(off_cam, az_alt_to_enu(0.0, 90.0));
    CHECK(poff.visible && near(poff.px, 250.0, 1e-4) && near(poff.py, 300.0, 1e-4));
}

void test_render_end_to_end()
{
    MtkHandle* h = mtk_create("./data", MITAKA_ASTRO_COMMONS_DIR);
    CHECK(h != nullptr);
    if (h == nullptr) {
        return;
    }

    constexpr int32_t kW = 256;
    constexpr int32_t kH = 256;
    const size_t bytes = static_cast<size_t>(kW) * static_cast<size_t>(kH) * 4u;
    std::vector<uint8_t> buf_a(bytes, 0u);
    std::vector<uint8_t> buf_b(bytes, 0u);
    std::vector<uint8_t> buf_c(bytes, 0u);

    const RenderStyle default_style{};

    /* 1. Perspective: lines ON vs OFF */
    MtkLayerFlags lines_on{};
    lines_on.constellation_lines = 1u;
    CHECK(mtk_set_layer_flags(h, &lines_on) == MTK_OK);
    CHECK(mtk_set_projection_mode(h, MTK_PROJ_PERSPECTIVE) == MTK_OK);
    CHECK(mtk_set_camera_look_at(h, 180.0, 35.0, 90.0) == MTK_OK);
    CHECK(mtk_render_rgba8(h, buf_a.data(), kW, kH) == MTK_OK);
    CHECK(count_non_bg(buf_a, default_style.background.r, default_style.background.g, default_style.background.b) > 0u);

    MtkLayerFlags all_off{};
    CHECK(mtk_set_layer_flags(h, &all_off) == MTK_OK);
    CHECK(mtk_render_rgba8(h, buf_b.data(), kW, kH) == MTK_OK);
    CHECK(count_non_bg(buf_b, default_style.background.r, default_style.background.g, default_style.background.b) == 0u);

    /* 2. Dome Fisheye: lines ON vs OFF, bounds ON, step_frame changes output, tilt/center changes output */
    CHECK(mtk_set_projection_mode(h, MTK_PROJ_DOME_FISHEYE) == MTK_OK);
    MtkDomeConfig base_dome{180.0, 0.0, 0.0, 0.0, kW, kH};
    CHECK(mtk_set_dome_config(h, &base_dome) == MTK_OK);

    CHECK(mtk_set_layer_flags(h, &all_off) == MTK_OK);
    CHECK(mtk_render_rgba8(h, buf_b.data(), kW, kH) == MTK_OK);
    CHECK(count_non_bg(buf_b, default_style.background.r, default_style.background.g, default_style.background.b) == 0u);

    MtkLayerFlags bounds_only{};
    bounds_only.constellation_bounds = 1u;
    CHECK(mtk_set_layer_flags(h, &bounds_only) == MTK_OK);
    CHECK(mtk_render_rgba8(h, buf_b.data(), kW, kH) == MTK_OK);
    CHECK(count_non_bg(buf_b, default_style.background.r, default_style.background.g, default_style.background.b) > 0u);

    CHECK(mtk_set_layer_flags(h, &lines_on) == MTK_OK);
    CHECK(mtk_render_rgba8(h, buf_a.data(), kW, kH) == MTK_OK);
    CHECK(count_non_bg(buf_a, default_style.background.r, default_style.background.g, default_style.background.b) > 0u);

    /* Advancing JD by 1 hour rotates the sky and changes rendered pixels */
    CHECK(mtk_step_frame(h, 3600.0) == MTK_OK);
    CHECK(mtk_render_rgba8(h, buf_b.data(), kW, kH) == MTK_OK);
    CHECK(buf_a != buf_b);

    /* Changing dome tilt / center offset changes rendered pixels */
    MtkDomeConfig shifted_dome{180.0, 20.0, 0.15, -0.1, kW, kH};
    CHECK(mtk_set_dome_config(h, &shifted_dome) == MTK_OK);
    CHECK(mtk_render_rgba8(h, buf_c.data(), kW, kH) == MTK_OK);
    CHECK(buf_b != buf_c);

    mtk_destroy(h);
}

} // namespace

int main()
{
    test_loader();
    test_slerp();
    test_projections();
    test_render_end_to_end();

    if (g_failures > 0) {
        std::cerr << "test_astro_commons_and_render: " << g_failures << " failure(s)\n";
        return 1;
    }
    std::cout << "test_astro_commons_and_render: all checks passed\n";
    return 0;
}
