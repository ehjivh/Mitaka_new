/**************************************************************************************************
Mitaka_new — MitakaCore C-ABI Smoke Test (SPEC_v2 Section 4)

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
#include "mitaka_c_api.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#ifndef MITAKA_ASTRO_COMMONS_DIR
#define MITAKA_ASTRO_COMMONS_DIR "./external/Astro_Commons"
#endif

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, int line)
{
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << '\n';
        ++g_failures;
    }
}

bool near(double a, double b, double eps = 1e-9)
{
    return std::fabs(a - b) <= eps;
}

size_t count_non_background_pixels(const std::vector<uint8_t>& rgba, uint8_t bg_r, uint8_t bg_g, uint8_t bg_b)
{
    size_t count = 0;
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        if (rgba[i] != bg_r || rgba[i + 1] != bg_g || rgba[i + 2] != bg_b) {
            ++count;
        }
    }
    return count;
}

#define CHECK(expr) check((expr), #expr, __LINE__)

} // namespace

int main()
{
    /* NULL destroy must be safe */
    mtk_destroy(nullptr);

    /* Create handle with real vendored Astro_Commons & verify default state snapshot */
    MtkHandle* h = mtk_create("./data", MITAKA_ASTRO_COMMONS_DIR);
    CHECK(h != nullptr);
    if (h == nullptr) {
        return 1;
    }

    MtkStateSnapshot snap{};
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.projection_mode == MTK_PROJ_PERSPECTIVE);
    CHECK(near(snap.dome_config.fov_deg, 180.0));
    CHECK(near(snap.dome_config.tilt_deg, 0.0));
    CHECK(near(snap.dome_config.center_x, 0.0));
    CHECK(near(snap.dome_config.center_y, 0.0));
    CHECK(snap.dome_config.output_width == 1024);
    CHECK(snap.dome_config.output_height == 1024);
    CHECK(snap.layer_flags.constellation_lines == 1u);
    CHECK(snap.layer_flags.constellation_bounds == 0u);
    CHECK(snap.layer_flags.constellation_labels == 1u);
    CHECK(snap.layer_flags.atmosphere == 1u);
    CHECK(near(snap.observer_lat_deg, 35.6725));
    CHECK(near(snap.observer_lon_deg, 139.54125));
    CHECK(near(snap.observer_alt_m, 58.0));
    CHECK(near(snap.jd_utc, 2451545.0));
    CHECK(near(snap.bortle_scale, 4.0, 1e-5));
    CHECK(near(snap.camera_az_deg, 180.0));
    CHECK(near(snap.camera_alt_deg, 30.0));
    CHECK(near(snap.camera_fov_deg, 60.0));
    CHECK(snap.pointer_visible == 0u);
    CHECK(std::strlen(mtk_last_error(h)) == 0);

    /* 1. Projection mode */
    CHECK(mtk_set_projection_mode(h, MTK_PROJ_DOME_FISHEYE) == MTK_OK);
    CHECK(mtk_set_projection_mode(h, MTK_PROJ_DOME_WARPED) == MTK_OK);
    CHECK(mtk_set_projection_mode(h, static_cast<MtkProjectionMode>(99)) != MTK_OK);
    CHECK(std::strlen(mtk_last_error(h)) > 0);
    CHECK(mtk_set_projection_mode(h, MTK_PROJ_DOME_FISHEYE) == MTK_OK);
    CHECK(std::strlen(mtk_last_error(h)) == 0);

    /* 2. Dome config */
    MtkDomeConfig dome{};
    dome.fov_deg = 210.0;
    dome.tilt_deg = 25.0;
    dome.center_x = -0.1;
    dome.center_y = 0.2;
    dome.output_width = 4096;
    dome.output_height = 4096;
    CHECK(mtk_set_dome_config(h, &dome) == MTK_OK);

    /* 3. Layer flags (non-zero normalized to 1) */
    MtkLayerFlags layers{};
    layers.constellation_lines = 5u;
    layers.constellation_bounds = 1u;
    layers.constellation_labels = 0u;
    layers.constellation_art = 1u;
    layers.eq_grid = 1u;
    layers.az_grid = 1u;
    layers.ecliptic_line = 1u;
    layers.atmosphere = 0u;
    layers.milky_way = 1u;
    layers.landscape = 0u;
    CHECK(mtk_set_layer_flags(h, &layers) == MTK_OK);

    /* 4. Observer */
    CHECK(mtk_set_observer(h, 19.8207, -155.4681, 4207.0) == MTK_OK);

    /* 5. Julian Date */
    CHECK(mtk_set_jd(h, 2461402.5) == MTK_OK);

    /* 6. Bortle scale */
    CHECK(mtk_set_bortle_scale(h, 1.5f) == MTK_OK);

    /* 7. Camera look-at (negative azimuth wraps into [0, 360)) */
    CHECK(mtk_set_camera_look_at(h, -30.0, 45.0, 90.0) == MTK_OK);

    /* 8. Pointer */
    CHECK(mtk_set_pointer(h, 3u, 0.25, -0.5) == MTK_OK);

    /* Verify all 8 updated groups via snapshot */
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.projection_mode == MTK_PROJ_DOME_FISHEYE);
    CHECK(near(snap.dome_config.fov_deg, 210.0));
    CHECK(near(snap.dome_config.tilt_deg, 25.0));
    CHECK(near(snap.dome_config.center_x, -0.1));
    CHECK(near(snap.dome_config.center_y, 0.2));
    CHECK(snap.dome_config.output_width == 4096);
    CHECK(snap.dome_config.output_height == 4096);
    CHECK(snap.layer_flags.constellation_lines == 1u);
    CHECK(snap.layer_flags.constellation_bounds == 1u);
    CHECK(snap.layer_flags.constellation_labels == 0u);
    CHECK(snap.layer_flags.constellation_art == 1u);
    CHECK(snap.layer_flags.eq_grid == 1u);
    CHECK(snap.layer_flags.az_grid == 1u);
    CHECK(snap.layer_flags.ecliptic_line == 1u);
    CHECK(snap.layer_flags.atmosphere == 0u);
    CHECK(snap.layer_flags.milky_way == 1u);
    CHECK(snap.layer_flags.landscape == 0u);
    CHECK(near(snap.observer_lat_deg, 19.8207));
    CHECK(near(snap.observer_lon_deg, -155.4681));
    CHECK(near(snap.observer_alt_m, 4207.0));
    CHECK(near(snap.jd_utc, 2461402.5));
    CHECK(near(snap.bortle_scale, 1.5, 1e-5));
    CHECK(near(snap.camera_az_deg, 330.0));
    CHECK(near(snap.camera_alt_deg, 45.0));
    CHECK(near(snap.camera_fov_deg, 90.0));
    CHECK(snap.pointer_visible == 1u);
    CHECK(near(snap.pointer_norm_x, 0.25));
    CHECK(near(snap.pointer_norm_y, -0.5));

    /* Error & validation cases */
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    CHECK(mtk_set_projection_mode(nullptr, MTK_PROJ_PERSPECTIVE) == MTK_ERR_INVALID_HANDLE);
    CHECK(std::strlen(mtk_last_error(nullptr)) > 0);
    CHECK(mtk_get_state_snapshot(h, nullptr) == MTK_ERR_INVALID_ARGUMENT);
    CHECK(mtk_set_dome_config(h, nullptr) == MTK_ERR_INVALID_ARGUMENT);
    CHECK(mtk_set_layer_flags(h, nullptr) == MTK_ERR_INVALID_ARGUMENT);

    MtkDomeConfig bad_dome = dome;
    bad_dome.fov_deg = 400.0;
    CHECK(mtk_set_dome_config(h, &bad_dome) == MTK_ERR_OUT_OF_RANGE);
    CHECK(std::strlen(mtk_last_error(h)) > 0);

    CHECK(mtk_set_observer(h, 91.0, 0.0, 0.0) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_set_observer(h, 0.0, 181.0, 0.0) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_set_observer(h, nan, 0.0, 0.0) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_set_jd(h, inf) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_set_bortle_scale(h, 0.5f) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_set_bortle_scale(h, 9.5f) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_set_camera_look_at(h, 0.0, 95.0, 60.0) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_set_camera_look_at(h, 0.0, 0.0, 180.0) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_set_pointer(h, 1u, 1.5, 0.0) == MTK_ERR_OUT_OF_RANGE);

    /* Unconnected Phase 4 function must NOT silently succeed */
    CHECK(mtk_load_warp_mesh(h, "") == MTK_ERR_INVALID_ARGUMENT);
    CHECK(mtk_load_warp_mesh(h, "dome_warp.obj") == MTK_ERR_NOT_CONNECTED);
    CHECK(std::strstr(mtk_last_error(h), "Phase 4") != nullptr);

    /* Phase 3: mtk_exec_json_command is now connected; unknown command returns MTK_ERR_INVALID_ARGUMENT */
    CHECK(mtk_exec_json_command(h, "") == MTK_ERR_INVALID_ARGUMENT);
    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"noop\"}") == MTK_ERR_INVALID_ARGUMENT);
    CHECK(std::strlen(mtk_last_error(h)) > 0);

    /* Phase 2: mtk_step_frame advances JD, frame_count, and accumulated_dt_sec */
    CHECK(mtk_step_frame(h, -1.0) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_step_frame(h, nan) == MTK_ERR_OUT_OF_RANGE);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    const double jd_before = snap.jd_utc;
    const double dt_step = 3600.0; /* 1 hour */
    CHECK(mtk_step_frame(h, dt_step) == MTK_OK);
    CHECK(mtk_step_frame(h, 60.0) == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.jd_utc, jd_before + (dt_step + 60.0) / 86400.0, 1e-10));
    CHECK(snap.frame_count == 2u);
    CHECK(near(snap.accumulated_dt_sec, dt_step + 60.0, 1e-9));

    /* Phase 2: mtk_render_rgba8 validation and rendering */
    constexpr int32_t kW = 128;
    constexpr int32_t kH = 128;
    std::vector<uint8_t> rgba(static_cast<size_t>(kW) * static_cast<size_t>(kH) * 4u, 0u);
    CHECK(mtk_render_rgba8(h, nullptr, kW, kH) == MTK_ERR_INVALID_ARGUMENT);
    CHECK(mtk_render_rgba8(h, rgba.data(), 0, kH) == MTK_ERR_OUT_OF_RANGE);

    /* Warped mode remains Phase 4 */
    CHECK(mtk_set_projection_mode(h, MTK_PROJ_DOME_WARPED) == MTK_OK);
    CHECK(mtk_render_rgba8(h, rgba.data(), kW, kH) == MTK_ERR_NOT_CONNECTED);
    CHECK(std::strstr(mtk_last_error(h), "Phase 4") != nullptr);

    /* Render dome fisheye with lines ON and pointer OFF */
    CHECK(mtk_set_pointer(h, 0u, 0.0, 0.0) == MTK_OK);
    CHECK(mtk_set_projection_mode(h, MTK_PROJ_DOME_FISHEYE) == MTK_OK);
    MtkDomeConfig std_dome{180.0, 0.0, 0.0, 0.0, kW, kH};
    CHECK(mtk_set_dome_config(h, &std_dome) == MTK_OK);
    CHECK(mtk_render_rgba8(h, rgba.data(), kW, kH) == MTK_OK);
    const size_t dome_non_bg = count_non_background_pixels(rgba, rgba[0], rgba[1], rgba[2]);
    CHECK(dome_non_bg > 0u);

    /* Render with all drawable layers OFF -> strictly uniform background */
    MtkLayerFlags off_layers{};
    CHECK(mtk_set_layer_flags(h, &off_layers) == MTK_OK);
    CHECK(mtk_render_rgba8(h, rgba.data(), kW, kH) == MTK_OK);
    CHECK(count_non_background_pixels(rgba, rgba[0], rgba[1], rgba[2]) == 0u);

    /* Render perspective mode with lines ON */
    CHECK(mtk_set_projection_mode(h, MTK_PROJ_PERSPECTIVE) == MTK_OK);
    MtkLayerFlags lines_only{};
    lines_only.constellation_lines = 1u;
    CHECK(mtk_set_layer_flags(h, &lines_only) == MTK_OK);
    CHECK(mtk_set_camera_look_at(h, 180.0, 30.0, 90.0) == MTK_OK);
    CHECK(mtk_render_rgba8(h, rgba.data(), kW, kH) == MTK_OK);
    CHECK(count_non_background_pixels(rgba, 5u, 9u, 18u) > 0u);

    mtk_destroy(h);

    /* SPEC_v2 2.2 fallback: missing directory disables constellation layers without crashing */
    {
        MtkHandle* missing = mtk_create("./data", "/nonexistent/astro_commons_missing_dir");
        CHECK(missing != nullptr);
        if (missing != nullptr) {
            CHECK(std::strlen(mtk_last_error(missing)) > 0);
            MtkStateSnapshot ms{};
            CHECK(mtk_get_state_snapshot(missing, &ms) == MTK_OK);
            CHECK(ms.layer_flags.constellation_lines == 0u);
            CHECK(ms.layer_flags.constellation_bounds == 0u);
            std::vector<uint8_t> buf(64 * 64 * 4, 0u);
            CHECK(mtk_render_rgba8(missing, buf.data(), 64, 64) == MTK_OK);
            CHECK(count_non_background_pixels(buf, 5u, 9u, 18u) == 0u);
            mtk_destroy(missing);
        }
    }

    /* SPEC_v2 2.2 fallback: corrupt JSON file disables constellation layers without crashing */
    {
        const std::filesystem::path tmp_dir =
            std::filesystem::temp_directory_path() / "mitaka_corrupt_astro_test";
        std::error_code ec;
        std::filesystem::remove_all(tmp_dir, ec);
        std::filesystem::create_directories(tmp_dir / "mitaka", ec);
        std::filesystem::create_directories(tmp_dir / "hip", ec);

        {
            std::ofstream ofs(tmp_dir / "hip" / "hip_constellation_line_star.csv");
            ofs << "677,0,8,23.17,29,5,27.00,2.07,33.60,0,0,0,0,B9p\n";
        }
        {
            std::ofstream ofs(tmp_dir / "mitaka" / "constellation_lines.json");
            ofs << "{ \"ConstellationLines\": [ INVALID JSON";
        }

        const std::string tmp_path_str = tmp_dir.string();
        MtkHandle* corrupt = mtk_create("./data", tmp_path_str.c_str());
        CHECK(corrupt != nullptr);
        if (corrupt != nullptr) {
            CHECK(std::strlen(mtk_last_error(corrupt)) > 0);
            MtkStateSnapshot cs{};
            CHECK(mtk_get_state_snapshot(corrupt, &cs) == MTK_OK);
            CHECK(cs.layer_flags.constellation_lines == 0u);
            std::vector<uint8_t> buf(64 * 64 * 4, 0u);
            CHECK(mtk_render_rgba8(corrupt, buf.data(), 64, 64) == MTK_OK);
            CHECK(count_non_background_pixels(buf, 5u, 9u, 18u) == 0u);
            mtk_destroy(corrupt);
        }
        std::filesystem::remove_all(tmp_dir, ec);
    }

    /* Repeated create / step / render / destroy stress test (leak & crash guard) */
    for (int iter = 0; iter < 50; ++iter) {
        MtkHandle* lh = mtk_create("./data", MITAKA_ASTRO_COMMONS_DIR);
        CHECK(lh != nullptr);
        if (lh != nullptr) {
            std::vector<uint8_t> buf(64 * 64 * 4, 0u);
            CHECK(mtk_step_frame(lh, 1.0 / 60.0) == MTK_OK);
            CHECK(mtk_render_rgba8(lh, buf.data(), 64, 64) == MTK_OK);
            mtk_destroy(lh);
        }
    }

    if (g_failures > 0) {
        std::cerr << "test_mitaka_c_api: " << g_failures << " failure(s)\n";
        return 1;
    }
    std::cout << "test_mitaka_c_api: all checks passed\n";
    return 0;
}
