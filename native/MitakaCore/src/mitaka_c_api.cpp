/**************************************************************************************************
Mitaka_new — MitakaCore C-ABI Implementation (SPEC_v2 Section 4)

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
#include "astro_commons_loader.h"
#include "slerp_constellation.h"
#include "software_renderer.h"

#include <cmath>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#ifdef MITAKA_CORE_LINK_LEGACY
#include "mtk_mode.h"
#include "mtk_switches.h"
#include "mtk_time.h"
#endif

namespace {

thread_local std::string g_tls_last_error;

constexpr const char* kNullHandleError = "Invalid handle (handle is NULL)";

void set_tls_error(const char* message)
{
    g_tls_last_error = (message != nullptr) ? message : "";
}

void clear_error(std::string& target)
{
    target.clear();
    g_tls_last_error.clear();
}

int32_t fail(std::string& target, MtkErrorCode code, const std::string& message)
{
    target = message;
    g_tls_last_error = message;
    return static_cast<int32_t>(code);
}

int32_t fail_null_handle()
{
    set_tls_error(kNullHandleError);
    return static_cast<int32_t>(MTK_ERR_INVALID_HANDLE);
}

double normalize_azimuth_deg(double az_deg)
{
    double wrapped = std::fmod(az_deg, 360.0);
    if (wrapped < 0.0) {
        wrapped += 360.0;
    }
    if (wrapped >= 360.0) {
        wrapped = 0.0;
    }
    return wrapped;
}

uint8_t to_bool_flag(uint8_t value)
{
    return value != 0u ? 1u : 0u;
}

MtkLayerFlags default_layer_flags()
{
    MtkLayerFlags flags{};
    flags.constellation_lines = 1u;
    flags.constellation_bounds = 0u;
    flags.constellation_labels = 1u;
    flags.constellation_art = 0u;
    flags.eq_grid = 0u;
    flags.az_grid = 0u;
    flags.ecliptic_line = 0u;
    flags.atmosphere = 1u;
    flags.milky_way = 1u;
    flags.landscape = 1u;
    return flags;
}

MtkDomeConfig default_dome_config()
{
    MtkDomeConfig cfg{};
    cfg.fov_deg = 180.0;
    cfg.tilt_deg = 0.0;
    cfg.center_x = 0.0;
    cfg.center_y = 0.0;
    cfg.output_width = 1024;
    cfg.output_height = 1024;
    return cfg;
}

#ifdef MITAKA_CORE_LINK_LEGACY
void sync_projection_mode_to_legacy(MtkProjectionMode mode)
{
    switch (mode) {
        case MTK_PROJ_PERSPECTIVE:
            set_display_mode(static_cast<char>(DISPMODE_NORMAL));
            break;
        case MTK_PROJ_DOME_FISHEYE:
        case MTK_PROJ_DOME_WARPED:
            set_display_mode(static_cast<char>(DISPMODE_DOME_MASTER));
            break;
        default:
            break;
    }
}

void sync_layer_flags_to_legacy(const MtkLayerFlags& flags)
{
    char sw_cnst = 0;
    if (flags.constellation_labels != 0u) { sw_cnst |= CNST_NAME; }
    if (flags.constellation_lines != 0u)  { sw_cnst |= CNST_LINE; }
    if (flags.constellation_art != 0u)    { sw_cnst |= CNST_ILLUST; }
    if (flags.constellation_bounds != 0u) { sw_cnst |= CNST_BND; }
    swConstellation = sw_cnst;

    bCelestialGrid = (flags.eq_grid != 0u);
    bHorizonCoord  = (flags.az_grid != 0u);
    bEcliptic      = (flags.ecliptic_line != 0u);
    AtmosphereMode = (flags.atmosphere != 0u) ? ATMOSPHERE_MULTIPLE : ATMOSPHERE_NONE;
    tyMilkyWay     = (flags.milky_way != 0u) ? MILKYWAY_VISIBLE : MILKYWAY_NONE;
}
#endif

} // namespace

struct MtkHandle {
    mutable std::mutex mutex;
    std::string data_root;
    std::string astro_commons_path;
    MtkProjectionMode projection_mode = MTK_PROJ_PERSPECTIVE;
    MtkDomeConfig dome_config = default_dome_config();
    MtkLayerFlags layer_flags = default_layer_flags();
    /* Default observer: Mitaka, NAOJ (matches Mitaka/mtk_location.cpp) */
    double observer_lat_deg = 35.6725;
    double observer_lon_deg = 139.54125;
    double observer_alt_m = 58.0;
    double jd_utc = 2451545.0; /* J2000.0 */
    float bortle_scale = 4.0f;
    double camera_az_deg = 180.0;
    double camera_alt_deg = 30.0;
    double camera_fov_deg = 60.0;
    uint8_t pointer_visible = 0u;
    double pointer_norm_x = 0.0;
    double pointer_norm_y = 0.0;
    uint64_t frame_count = 0u;
    double accumulated_dt_sec = 0.0;
    std::string last_error;

    /* Phase 2: normalized Astro_Commons data, SLERP cache, and software renderer style */
    mitaka::core::AstroCommonsBundle astro_bundle;
    mitaka::core::RenderStyle render_style;
    double cached_step_deg = 0.0;
    std::vector<mitaka::core::TessellatedPolyline> cached_lines;
    std::vector<mitaka::core::TessellatedPolyline> cached_bounds;
};

extern "C" {

MTK_API MtkHandle* mtk_create(const char* data_root, const char* astro_commons_path)
{
    try {
        auto* handle = new MtkHandle();
        if (data_root != nullptr) {
            handle->data_root = data_root;
        }
        if (astro_commons_path != nullptr && astro_commons_path[0] != '\0') {
            handle->astro_commons_path = astro_commons_path;
            std::string load_err;
            const bool loaded_ok = mitaka::core::load_astro_commons_directory(
                handle->astro_commons_path,
                handle->astro_bundle,
                load_err);
            if (!handle->astro_bundle.lines_loaded) {
                handle->layer_flags.constellation_lines = 0u;
            }
            if (!handle->astro_bundle.boundaries_loaded) {
                handle->layer_flags.constellation_bounds = 0u;
            }
            if (!loaded_ok) {
                handle->last_error = load_err;
                set_tls_error(load_err.c_str());
            } else {
                clear_error(handle->last_error);
            }
        } else {
            /* SPEC_v2 Section 2.2: safely disable constellation layers when path is omitted */
            handle->layer_flags.constellation_lines = 0u;
            handle->layer_flags.constellation_bounds = 0u;
            const std::string msg = "astro_commons_path is NULL or empty (constellation layers disabled)";
            handle->last_error = msg;
            set_tls_error(msg.c_str());
        }

#ifdef MITAKA_CORE_LINK_LEGACY
        sync_projection_mode_to_legacy(handle->projection_mode);
        sync_layer_flags_to_legacy(handle->layer_flags);
        change_time_JD(handle->jd_utc);
#endif

        return handle;
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return nullptr;
    } catch (...) {
        set_tls_error("Failed to allocate MtkHandle (unknown exception)");
        return nullptr;
    }
}

MTK_API void mtk_destroy(MtkHandle* handle)
{
    if (handle == nullptr) {
        return;
    }
    try {
        delete handle;
    } catch (...) {
        set_tls_error("Exception suppressed during mtk_destroy");
    }
}

MTK_API int32_t mtk_set_projection_mode(MtkHandle* handle, MtkProjectionMode mode)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        switch (mode) {
            case MTK_PROJ_PERSPECTIVE:
            case MTK_PROJ_DOME_FISHEYE:
            case MTK_PROJ_DOME_WARPED:
                handle->projection_mode = mode;
#ifdef MITAKA_CORE_LINK_LEGACY
                sync_projection_mode_to_legacy(mode);
#endif
                clear_error(handle->last_error);
                return static_cast<int32_t>(MTK_OK);
            default:
                return fail(handle->last_error, MTK_ERR_INVALID_ARGUMENT,
                            "Invalid projection mode (expected 0=PERSPECTIVE, 1=DOME_FISHEYE, 2=DOME_WARPED)");
        }
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_set_projection_mode");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_set_dome_config(MtkHandle* handle, const MtkDomeConfig* config)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (config == nullptr) {
            return fail(handle->last_error, MTK_ERR_INVALID_ARGUMENT,
                        "config pointer must not be NULL");
        }
        if (!std::isfinite(config->fov_deg) || !std::isfinite(config->tilt_deg) ||
            !std::isfinite(config->center_x) || !std::isfinite(config->center_y)) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "MtkDomeConfig floating-point fields must be finite");
        }
        if (config->fov_deg <= 0.0 || config->fov_deg > 360.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "MtkDomeConfig.fov_deg must be in range (0, 360]");
        }
        if (config->tilt_deg < -90.0 || config->tilt_deg > 90.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "MtkDomeConfig.tilt_deg must be in range [-90, 90]");
        }
        if (config->center_x < -1.0 || config->center_x > 1.0 ||
            config->center_y < -1.0 || config->center_y > 1.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "MtkDomeConfig.center_x and center_y must be in range [-1.0, 1.0]");
        }
        if (config->output_width <= 0 || config->output_height <= 0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "MtkDomeConfig.output_width and output_height must be > 0");
        }

        handle->dome_config = *config;
        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_set_dome_config");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_load_warp_mesh(MtkHandle* handle, const char* mesh_file_path)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (mesh_file_path == nullptr || mesh_file_path[0] == '\0') {
            return fail(handle->last_error, MTK_ERR_INVALID_ARGUMENT,
                        "mesh_file_path must not be NULL or empty");
        }
        return fail(handle->last_error, MTK_ERR_NOT_CONNECTED,
                    "mtk_load_warp_mesh is not connected yet (Phase 4: warp mesh loader / mtk_dome_master distortion map integration pending)");
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_load_warp_mesh");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_set_layer_flags(MtkHandle* handle, const MtkLayerFlags* flags)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (flags == nullptr) {
            return fail(handle->last_error, MTK_ERR_INVALID_ARGUMENT,
                        "flags pointer must not be NULL");
        }

        MtkLayerFlags normalized{};
        normalized.constellation_lines  = to_bool_flag(flags->constellation_lines);
        normalized.constellation_bounds = to_bool_flag(flags->constellation_bounds);
        normalized.constellation_labels = to_bool_flag(flags->constellation_labels);
        normalized.constellation_art    = to_bool_flag(flags->constellation_art);
        normalized.eq_grid              = to_bool_flag(flags->eq_grid);
        normalized.az_grid              = to_bool_flag(flags->az_grid);
        normalized.ecliptic_line        = to_bool_flag(flags->ecliptic_line);
        normalized.atmosphere           = to_bool_flag(flags->atmosphere);
        normalized.milky_way            = to_bool_flag(flags->milky_way);
        normalized.landscape            = to_bool_flag(flags->landscape);

        handle->layer_flags = normalized;
#ifdef MITAKA_CORE_LINK_LEGACY
        sync_layer_flags_to_legacy(normalized);
#endif
        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_set_layer_flags");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_set_observer(MtkHandle* handle, double lat_deg, double lon_deg, double alt_m)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (!std::isfinite(lat_deg) || !std::isfinite(lon_deg) || !std::isfinite(alt_m)) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Observer coordinates (lat_deg, lon_deg, alt_m) must be finite");
        }
        if (lat_deg < -90.0 || lat_deg > 90.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Observer lat_deg must be in range [-90.0, 90.0]");
        }
        if (lon_deg < -180.0 || lon_deg > 180.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Observer lon_deg must be in range [-180.0, 180.0]");
        }
        if (alt_m < -500.0 || alt_m > 100000.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Observer alt_m must be in range [-500.0, 100000.0]");
        }

        handle->observer_lat_deg = lat_deg;
        handle->observer_lon_deg = lon_deg;
        handle->observer_alt_m = alt_m;
        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_set_observer");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_set_jd(MtkHandle* handle, double jd_utc)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (!std::isfinite(jd_utc)) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "jd_utc must be a finite number");
        }

        handle->jd_utc = jd_utc;
#ifdef MITAKA_CORE_LINK_LEGACY
        change_time_JD(jd_utc);
#endif
        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_set_jd");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_set_bortle_scale(MtkHandle* handle, float bortle_level)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (!std::isfinite(bortle_level) || bortle_level < 1.0f || bortle_level > 9.0f) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "bortle_level must be finite and in range [1.0, 9.0]");
        }

        handle->bortle_scale = bortle_level;
        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_set_bortle_scale");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_step_frame(MtkHandle* handle, double dt_sec)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (!std::isfinite(dt_sec) || dt_sec < 0.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "dt_sec must be finite and >= 0.0");
        }
        handle->jd_utc += dt_sec / 86400.0;
        handle->frame_count += 1u;
        handle->accumulated_dt_sec += dt_sec;
#ifdef MITAKA_CORE_LINK_LEGACY
        change_time_JD(handle->jd_utc);
#endif
        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_step_frame");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_set_camera_look_at(MtkHandle* handle, double az_deg, double alt_deg, double fov_deg)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (!std::isfinite(az_deg) || !std::isfinite(alt_deg) || !std::isfinite(fov_deg)) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Camera parameters (az_deg, alt_deg, fov_deg) must be finite");
        }
        if (alt_deg < -90.0 || alt_deg > 90.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Camera alt_deg must be in range [-90.0, 90.0]");
        }
        if (fov_deg <= 0.0 || fov_deg >= 180.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Camera fov_deg must be in range (0.0, 180.0)");
        }

        handle->camera_az_deg = normalize_azimuth_deg(az_deg);
        handle->camera_alt_deg = alt_deg;
        handle->camera_fov_deg = fov_deg;
        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_set_camera_look_at");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_set_pointer(MtkHandle* handle, uint8_t visible, double norm_x, double norm_y)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (!std::isfinite(norm_x) || !std::isfinite(norm_y)) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Pointer coordinates (norm_x, norm_y) must be finite");
        }
        if (norm_x < -1.0 || norm_x > 1.0 || norm_y < -1.0 || norm_y > 1.0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Pointer norm_x and norm_y must be in range [-1.0, 1.0]");
        }

        handle->pointer_visible = to_bool_flag(visible);
        handle->pointer_norm_x = norm_x;
        handle->pointer_norm_y = norm_y;
        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_set_pointer");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_exec_json_command(MtkHandle* handle, const char* json_cmd)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (json_cmd == nullptr || json_cmd[0] == '\0') {
            return fail(handle->last_error, MTK_ERR_INVALID_ARGUMENT,
                        "json_cmd must not be NULL or empty");
        }
        return fail(handle->last_error, MTK_ERR_NOT_CONNECTED,
                    "mtk_exec_json_command is not connected yet (Phase 3: JSON command protocol parser and dispatcher pending)");
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_exec_json_command");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API int32_t mtk_render_rgba8(MtkHandle* handle, uint8_t* out_rgba, int32_t width, int32_t height)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (out_rgba == nullptr) {
            return fail(handle->last_error, MTK_ERR_INVALID_ARGUMENT,
                        "out_rgba buffer pointer must not be NULL");
        }
        if (width <= 0 || height <= 0) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Render dimensions (width, height) must be > 0");
        }
        constexpr int64_t kMaxPixels = 64LL * 1024LL * 1024LL;
        if (static_cast<int64_t>(width) * static_cast<int64_t>(height) > kMaxPixels) {
            return fail(handle->last_error, MTK_ERR_OUT_OF_RANGE,
                        "Render dimensions exceed maximum supported pixel count");
        }
        if (handle->projection_mode == MTK_PROJ_DOME_WARPED) {
            return fail(handle->last_error, MTK_ERR_NOT_CONNECTED,
                        "mtk_render_rgba8 for MTK_PROJ_DOME_WARPED is not connected yet (Phase 4: warp mesh rendering pending)");
        }

        const double step_deg = mitaka::core::recommended_max_step_deg(
            handle->projection_mode, handle->camera_fov_deg);
        if (handle->cached_step_deg != step_deg) {
            if (handle->astro_bundle.lines_loaded) {
                mitaka::core::tessellate_dataset(
                    handle->astro_bundle.lines, step_deg, handle->cached_lines);
            } else {
                handle->cached_lines.clear();
            }
            if (handle->astro_bundle.boundaries_loaded) {
                mitaka::core::tessellate_dataset(
                    handle->astro_bundle.boundaries, step_deg, handle->cached_bounds);
            } else {
                handle->cached_bounds.clear();
            }
            handle->cached_step_deg = step_deg;
        }

        mitaka::core::RenderParams params{};
        params.projection_mode  = handle->projection_mode;
        params.dome_config      = handle->dome_config;
        params.layer_flags      = handle->layer_flags;
        params.observer_lat_deg = handle->observer_lat_deg;
        params.observer_lon_deg = handle->observer_lon_deg;
        params.jd_utc           = handle->jd_utc;
        params.camera_az_deg    = handle->camera_az_deg;
        params.camera_alt_deg   = handle->camera_alt_deg;
        params.camera_fov_deg   = handle->camera_fov_deg;
        params.pointer_visible  = handle->pointer_visible;
        params.pointer_norm_x   = handle->pointer_norm_x;
        params.pointer_norm_y   = handle->pointer_norm_y;

        mitaka::core::render_constellations_rgba8(
            params,
            handle->render_style,
            handle->astro_bundle.lines_loaded ? &handle->cached_lines : nullptr,
            handle->astro_bundle.boundaries_loaded ? &handle->cached_bounds : nullptr,
            out_rgba,
            width,
            height);

        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_render_rgba8");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

MTK_API const char* mtk_last_error(MtkHandle* handle)
{
    if (handle == nullptr) {
        return g_tls_last_error.empty() ? kNullHandleError : g_tls_last_error.c_str();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        return handle->last_error.c_str();
    } catch (...) {
        return "Internal error in mtk_last_error";
    }
}

MTK_API int32_t mtk_get_state_snapshot(const MtkHandle* handle, MtkStateSnapshot* out_snapshot)
{
    if (handle == nullptr) {
        return fail_null_handle();
    }
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (out_snapshot == nullptr) {
            set_tls_error("out_snapshot pointer must not be NULL");
            return static_cast<int32_t>(MTK_ERR_INVALID_ARGUMENT);
        }

        out_snapshot->projection_mode    = handle->projection_mode;
        out_snapshot->dome_config        = handle->dome_config;
        out_snapshot->layer_flags        = handle->layer_flags;
        out_snapshot->observer_lat_deg   = handle->observer_lat_deg;
        out_snapshot->observer_lon_deg   = handle->observer_lon_deg;
        out_snapshot->observer_alt_m     = handle->observer_alt_m;
        out_snapshot->jd_utc             = handle->jd_utc;
        out_snapshot->bortle_scale       = handle->bortle_scale;
        out_snapshot->camera_az_deg      = handle->camera_az_deg;
        out_snapshot->camera_alt_deg     = handle->camera_alt_deg;
        out_snapshot->camera_fov_deg     = handle->camera_fov_deg;
        out_snapshot->pointer_visible    = handle->pointer_visible;
        out_snapshot->pointer_norm_x     = handle->pointer_norm_x;
        out_snapshot->pointer_norm_y     = handle->pointer_norm_y;
        out_snapshot->frame_count        = handle->frame_count;
        out_snapshot->accumulated_dt_sec = handle->accumulated_dt_sec;
        g_tls_last_error.clear();
        return static_cast<int32_t>(MTK_OK);
    } catch (const std::exception& ex) {
        set_tls_error(ex.what());
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    } catch (...) {
        set_tls_error("Internal error in mtk_get_state_snapshot");
        return static_cast<int32_t>(MTK_ERR_INTERNAL);
    }
}

} // extern "C"
