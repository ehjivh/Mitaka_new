/**************************************************************************************************
Mitaka_new — MitakaCore JSON Command Unit Tests (SPEC_v2 Phase 3)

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
#include <iostream>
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

bool snapshots_equal(const MtkStateSnapshot& a, const MtkStateSnapshot& b)
{
    return a.projection_mode == b.projection_mode &&
           a.dome_config.fov_deg == b.dome_config.fov_deg &&
           a.dome_config.tilt_deg == b.dome_config.tilt_deg &&
           a.dome_config.center_x == b.dome_config.center_x &&
           a.dome_config.center_y == b.dome_config.center_y &&
           a.dome_config.output_width == b.dome_config.output_width &&
           a.dome_config.output_height == b.dome_config.output_height &&
           a.layer_flags.constellation_lines == b.layer_flags.constellation_lines &&
           a.layer_flags.constellation_bounds == b.layer_flags.constellation_bounds &&
           a.layer_flags.constellation_labels == b.layer_flags.constellation_labels &&
           a.layer_flags.constellation_art == b.layer_flags.constellation_art &&
           a.layer_flags.eq_grid == b.layer_flags.eq_grid &&
           a.layer_flags.az_grid == b.layer_flags.az_grid &&
           a.layer_flags.ecliptic_line == b.layer_flags.ecliptic_line &&
           a.layer_flags.atmosphere == b.layer_flags.atmosphere &&
           a.layer_flags.milky_way == b.layer_flags.milky_way &&
           a.layer_flags.landscape == b.layer_flags.landscape &&
           a.observer_lat_deg == b.observer_lat_deg &&
           a.observer_lon_deg == b.observer_lon_deg &&
           a.observer_alt_m == b.observer_alt_m &&
           a.jd_utc == b.jd_utc &&
           a.bortle_scale == b.bortle_scale &&
           a.camera_az_deg == b.camera_az_deg &&
           a.camera_alt_deg == b.camera_alt_deg &&
           a.camera_fov_deg == b.camera_fov_deg &&
           a.pointer_visible == b.pointer_visible &&
           a.pointer_norm_x == b.pointer_norm_x &&
           a.pointer_norm_y == b.pointer_norm_y &&
           a.frame_count == b.frame_count &&
           a.accumulated_dt_sec == b.accumulated_dt_sec;
}

#define CHECK(expr) check((expr), #expr, __LINE__)

void expect_reject_unchanged(MtkHandle* h, const char* json, int32_t expected_rc, int line)
{
    MtkStateSnapshot before{};
    MtkStateSnapshot after{};
    if (mtk_get_state_snapshot(h, &before) != MTK_OK) {
        std::cerr << "[FAIL] line " << line << ": failed to capture before snapshot\n";
        ++g_failures;
        return;
    }

    const int32_t rc = mtk_exec_json_command(h, json);
    if (rc != expected_rc) {
        std::cerr << "[FAIL] line " << line << ": expected rc=" << expected_rc
                  << ", got rc=" << rc << " for JSON: " << (json ? json : "<NULL>")
                  << " (err=" << mtk_last_error(h) << ")\n";
        ++g_failures;
    }
    const char* err = mtk_last_error(h);
    if (err == nullptr || std::strlen(err) == 0) {
        std::cerr << "[FAIL] line " << line << ": expected non-empty mtk_last_error for JSON: "
                  << (json ? json : "<NULL>") << '\n';
        ++g_failures;
    }
    if (mtk_get_state_snapshot(h, &after) != MTK_OK || !snapshots_equal(before, after)) {
        std::cerr << "[FAIL] line " << line << ": state was mutated on rejected JSON: "
                  << (json ? json : "<NULL>") << '\n';
        ++g_failures;
    }
}

#define EXPECT_REJECT(h, json, expected_rc) expect_reject_unchanged((h), (json), (expected_rc), __LINE__)

} // namespace

int main()
{
    /* NULL handle */
    CHECK(mtk_exec_json_command(nullptr, "{\"cmd\":\"set_jd\",\"jd_utc\":2451545.0}") == MTK_ERR_INVALID_HANDLE);
    CHECK(std::strlen(mtk_last_error(nullptr)) > 0);

    MtkHandle* h = mtk_create("./data", MITAKA_ASTRO_COMMONS_DIR);
    CHECK(h != nullptr);
    if (h == nullptr) {
        return 1;
    }

    MtkStateSnapshot snap{};

    /* 1. set_projection_mode (string and integer forms) */
    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_projection_mode\",\"mode\":\"dome_fisheye\"}") == MTK_OK);
    CHECK(std::strlen(mtk_last_error(h)) == 0);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.projection_mode == MTK_PROJ_DOME_FISHEYE);

    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_projection_mode\",\"mode\":2}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.projection_mode == MTK_PROJ_DOME_WARPED);

    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_projection_mode\",\"params\":{\"mode\":\"perspective\"}}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.projection_mode == MTK_PROJ_PERSPECTIVE);

    /* 2. set_layer_flags (full and partial, bool and 0/1) */
    CHECK(mtk_exec_json_command(
        h,
        "{\"cmd\":\"set_layer_flags\","
        "\"constellation_lines\":true,\"constellation_bounds\":1,"
        "\"constellation_labels\":false,\"constellation_art\":1,"
        "\"eq_grid\":1,\"az_grid\":true,\"ecliptic_line\":1,"
        "\"atmosphere\":false,\"milky_way\":0,\"landscape\":false}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.layer_flags.constellation_lines == 1u);
    CHECK(snap.layer_flags.constellation_bounds == 1u);
    CHECK(snap.layer_flags.constellation_labels == 0u);
    CHECK(snap.layer_flags.constellation_art == 1u);
    CHECK(snap.layer_flags.eq_grid == 1u);
    CHECK(snap.layer_flags.az_grid == 1u);
    CHECK(snap.layer_flags.ecliptic_line == 1u);
    CHECK(snap.layer_flags.atmosphere == 0u);
    CHECK(snap.layer_flags.milky_way == 0u);
    CHECK(snap.layer_flags.landscape == 0u);

    /* Partial update keeps unspecified flags */
    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_layer_flags\",\"eq_grid\":false,\"landscape\":true}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.layer_flags.eq_grid == 0u);
    CHECK(snap.layer_flags.landscape == 1u);
    CHECK(snap.layer_flags.constellation_bounds == 1u);
    CHECK(snap.layer_flags.atmosphere == 0u);

    /* 3. set_observer (with and without alt_m) */
    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_observer\",\"lat_deg\":19.8207,\"lon_deg\":-155.4681,\"alt_m\":4207.0}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.observer_lat_deg, 19.8207));
    CHECK(near(snap.observer_lon_deg, -155.4681));
    CHECK(near(snap.observer_alt_m, 4207.0));

    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_observer\",\"lat_deg\":-23.029,\"lon_deg\":-67.755}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.observer_lat_deg, -23.029));
    CHECK(near(snap.observer_lon_deg, -67.755));
    CHECK(near(snap.observer_alt_m, 4207.0)); /* preserved when omitted */

    /* 4. set_jd (jd_utc and jd aliases) */
    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_jd\",\"jd_utc\":2461402.5}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.jd_utc, 2461402.5));

    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_jd\",\"jd\":2460000.25}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.jd_utc, 2460000.25));

    /* 5. set_bortle_scale (bortle_level, bortle_scale, bortle) */
    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_bortle_scale\",\"bortle_level\":2.5}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.bortle_scale, 2.5, 1e-5));

    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_bortle_scale\",\"bortle_scale\":7.0}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.bortle_scale, 7.0, 1e-5));

    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_bortle_scale\",\"bortle\":1.0}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.bortle_scale, 1.0, 1e-5));

    /* 6. set_dome_config (full and partial) */
    CHECK(mtk_exec_json_command(
        h,
        "{\"cmd\":\"set_dome_config\",\"fov_deg\":210,\"tilt_deg\":25,"
        "\"center_x\":-0.15,\"center_y\":0.25,\"output_width\":2048,\"output_height\":2048}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.dome_config.fov_deg, 210.0));
    CHECK(near(snap.dome_config.tilt_deg, 25.0));
    CHECK(near(snap.dome_config.center_x, -0.15));
    CHECK(near(snap.dome_config.center_y, 0.25));
    CHECK(snap.dome_config.output_width == 2048);
    CHECK(snap.dome_config.output_height == 2048);

    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_dome_config\",\"tilt_deg\":12.5}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.dome_config.fov_deg, 210.0));
    CHECK(near(snap.dome_config.tilt_deg, 12.5));

    /* 7. set_camera_look_at & alias set_camera */
    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_camera_look_at\",\"az_deg\":-45,\"alt_deg\":40,\"fov_deg\":80}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.camera_az_deg, 315.0));
    CHECK(near(snap.camera_alt_deg, 40.0));
    CHECK(near(snap.camera_fov_deg, 80.0));

    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_camera\",\"fov_deg\":55}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.camera_az_deg, 315.0));
    CHECK(near(snap.camera_alt_deg, 40.0));
    CHECK(near(snap.camera_fov_deg, 55.0));

    /* 8. set_pointer */
    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_pointer\",\"visible\":true,\"norm_x\":0.4,\"norm_y\":-0.6}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.pointer_visible == 1u);
    CHECK(near(snap.pointer_norm_x, 0.4));
    CHECK(near(snap.pointer_norm_y, -0.6));

    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"set_pointer\",\"visible\":0}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.pointer_visible == 0u);
    CHECK(near(snap.pointer_norm_x, 0.4));

    /* 9. step_frame */
    const double jd_before = snap.jd_utc;
    const uint64_t frames_before = snap.frame_count;
    const double dt_before = snap.accumulated_dt_sec;
    CHECK(mtk_exec_json_command(h, "{\"cmd\":\"step_frame\",\"dt_sec\":3600}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.jd_utc, jd_before + 3600.0 / 86400.0, 1e-10));
    CHECK(snap.frame_count == frames_before + 1u);
    CHECK(near(snap.accumulated_dt_sec, dt_before + 3600.0));

    /* 10. Batch forms: {"cmd":"batch","commands":[...]}, top-level array, and {"commands":[...]} */
    CHECK(mtk_exec_json_command(
        h,
        "{\"cmd\":\"batch\",\"commands\":["
        "{\"cmd\":\"set_projection_mode\",\"mode\":\"dome_fisheye\"},"
        "{\"cmd\":\"set_bortle_scale\",\"bortle_level\":3.5},"
        "{\"cmd\":\"step_frame\",\"dt_sec\":120}"
        "]}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.projection_mode == MTK_PROJ_DOME_FISHEYE);
    CHECK(near(snap.bortle_scale, 3.5, 1e-5));
    CHECK(snap.frame_count == frames_before + 2u);

    CHECK(mtk_exec_json_command(
        h,
        "[{\"cmd\":\"set_projection_mode\",\"mode\":\"perspective\"},"
        "{\"cmd\":\"set_camera_look_at\",\"az_deg\":180,\"alt_deg\":30,\"fov_deg\":65}]") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(snap.projection_mode == MTK_PROJ_PERSPECTIVE);
    CHECK(near(snap.camera_az_deg, 180.0));

    CHECK(mtk_exec_json_command(
        h,
        "{\"commands\":[{\"cmd\":\"set_jd\",\"jd_utc\":2451545.0},{\"cmd\":\"set_bortle_scale\",\"bortle_level\":4.0}]}") == MTK_OK);
    CHECK(mtk_get_state_snapshot(h, &snap) == MTK_OK);
    CHECK(near(snap.jd_utc, 2451545.0));
    CHECK(near(snap.bortle_scale, 4.0, 1e-5));

    /* Verify rendering succeeds cleanly after JSON commands */
    std::vector<uint8_t> rgba(128 * 128 * 4, 0u);
    CHECK(mtk_render_rgba8(h, rgba.data(), 128, 128) == MTK_OK);

    /* =====================================================================
     * Error & atomic rollback cases (state MUST remain completely unchanged)
     * ===================================================================== */
    EXPECT_REJECT(h, nullptr, MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "", MTK_ERR_INVALID_ARGUMENT);

    /* Malformed JSON */
    EXPECT_REJECT(h, "{", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_jd\",\"jd_utc\":1} trailing", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_jd\\x\"}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "not_json", MTK_ERR_INVALID_ARGUMENT);

    /* Excessive nesting */
    {
        std::string deep(80, '[');
        deep.append(80, ']');
        EXPECT_REJECT(h, deep.c_str(), MTK_ERR_INVALID_ARGUMENT);
    }

    /* Invalid roots & empty batches */
    EXPECT_REJECT(h, "42", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "\"hello\"", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "true", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "null", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "[]", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"batch\",\"commands\":[]}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"commands\":[]}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":123}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"unknown_command\"}", MTK_ERR_INVALID_ARGUMENT);

    /* Unknown keys & extra fields */
    EXPECT_REJECT(h, "{\"cmd\":\"set_layer_flags\",\"bogus\":true}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_dome_config\",\"radius\":100}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_camera_look_at\",\"roll_deg\":5}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_observer\",\"lat_deg\":35,\"lon_deg\":139,\"extra\":1}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_jd\",\"params\":{\"jd_utc\":2451545},\"jd_utc\":2451545}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_jd\",\"jd_utc\":2451545,\"jd\":2451546}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_bortle_scale\",\"bortle_level\":2,\"bortle\":3}", MTK_ERR_INVALID_ARGUMENT);

    /* Wrong types */
    EXPECT_REJECT(h, "{\"cmd\":\"set_jd\",\"jd_utc\":\"2451545\"}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_dome_config\",\"output_width\":1024.5}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_pointer\",\"visible\":\"yes\"}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_pointer\",\"visible\":2}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_jd\",\"params\":123}", MTK_ERR_INVALID_ARGUMENT);
    EXPECT_REJECT(h, "{\"cmd\":\"set_projection_mode\",\"mode\":\"invalid_mode\"}", MTK_ERR_INVALID_ARGUMENT);

    /* Out-of-range values */
    EXPECT_REJECT(h, "{\"cmd\":\"set_projection_mode\",\"mode\":9}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_observer\",\"lat_deg\":91,\"lon_deg\":0}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_observer\",\"lat_deg\":0,\"lon_deg\":-181}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_observer\",\"lat_deg\":0,\"lon_deg\":0,\"alt_m\":-600}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_bortle_scale\",\"bortle_level\":0.5}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_bortle_scale\",\"bortle_level\":9.5}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_dome_config\",\"fov_deg\":0}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_dome_config\",\"fov_deg\":361}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_dome_config\",\"tilt_deg\":91}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_dome_config\",\"center_x\":1.5}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_dome_config\",\"output_width\":0}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_camera_look_at\",\"alt_deg\":-91}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_camera_look_at\",\"fov_deg\":180}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"set_pointer\",\"visible\":true,\"norm_y\":-1.1}", MTK_ERR_OUT_OF_RANGE);
    EXPECT_REJECT(h, "{\"cmd\":\"step_frame\",\"dt_sec\":-0.1}", MTK_ERR_OUT_OF_RANGE);

    /* Mid-batch atomic rollback: commands 1 & 2 succeed, command 3 fails -> NOTHING committed */
    EXPECT_REJECT(
        h,
        "{\"cmd\":\"batch\",\"commands\":["
        "{\"cmd\":\"set_jd\",\"jd_utc\":2499999.0},"
        "{\"cmd\":\"set_bortle_scale\",\"bortle_level\":8.5},"
        "{\"cmd\":\"set_observer\",\"lat_deg\":999,\"lon_deg\":0}"
        "]}",
        MTK_ERR_OUT_OF_RANGE);

    mtk_destroy(h);

    if (g_failures > 0) {
        std::cerr << "test_json_command: " << g_failures << " failure(s)\n";
        return 1;
    }
    std::cout << "test_json_command: all checks passed\n";
    return 0;
}
