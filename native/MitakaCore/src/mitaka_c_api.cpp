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
#include "mini_json.h"
#include "slerp_constellation.h"
#include "software_renderer.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <mutex>
#include <string>
#include <string_view>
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

/* ----------------------------------------------------------------------------------------------
 * Phase 3: Atomic JSON command staging state and dispatcher (mtk_exec_json_command)
 * ---------------------------------------------------------------------------------------------- */
struct MtkMutableState {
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
};

constexpr size_t kMaxBatchCommands = 256;
constexpr int kMaxBatchDepth = 4;

bool set_json_err(
    MtkErrorCode& out_code,
    std::string& out_msg,
    MtkErrorCode code,
    const std::string& msg)
{
    out_code = code;
    out_msg = msg;
    return false;
}

bool parse_json_finite_double(
    const mitaka::core::JsonValue& val,
    std::string_view field_name,
    double& out_val,
    MtkErrorCode& out_code,
    std::string& out_msg)
{
    if (!val.is_number()) {
        return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                            "Field '" + std::string(field_name) + "' must be a number");
    }
    const double d = val.as_number();
    if (!std::isfinite(d)) {
        return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                            "Field '" + std::string(field_name) + "' must be finite");
    }
    out_val = d;
    return true;
}

bool parse_json_strict_int32(
    const mitaka::core::JsonValue& val,
    std::string_view field_name,
    int32_t& out_val,
    MtkErrorCode& out_code,
    std::string& out_msg)
{
    if (!val.is_number()) {
        return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                            "Field '" + std::string(field_name) + "' must be an integer");
    }
    const double d = val.as_number();
    if (!std::isfinite(d)) {
        return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                            "Field '" + std::string(field_name) + "' must be finite");
    }
    if (std::trunc(d) != d) {
        return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                            "Field '" + std::string(field_name) + "' must be an integer (no fractional part)");
    }
    if (d < static_cast<double>((std::numeric_limits<int32_t>::min)()) ||
        d > static_cast<double>((std::numeric_limits<int32_t>::max)())) {
        return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                            "Field '" + std::string(field_name) + "' overflows 32-bit integer");
    }
    out_val = static_cast<int32_t>(d);
    return true;
}

bool parse_json_bool_or_01(
    const mitaka::core::JsonValue& val,
    std::string_view field_name,
    uint8_t& out_val,
    MtkErrorCode& out_code,
    std::string& out_msg)
{
    if (val.is_bool()) {
        out_val = val.as_bool() ? 1u : 0u;
        return true;
    }
    if (val.is_number()) {
        const double d = val.as_number();
        if (std::isfinite(d) && std::trunc(d) == d) {
            if (d == 0.0) {
                out_val = 0u;
                return true;
            }
            if (d == 1.0) {
                out_val = 1u;
                return true;
            }
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "Field '" + std::string(field_name) + "' numeric flag must be 0 or 1");
        }
    }
    return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                        "Field '" + std::string(field_name) + "' must be a boolean or 0/1");
}

bool is_known_key(std::string_view key, std::initializer_list<std::string_view> allowed)
{
    for (std::string_view candidate : allowed) {
        if (key == candidate) {
            return true;
        }
    }
    return false;
}

bool validate_allowed_keys(
    const mitaka::core::JsonObject& obj,
    std::string_view cmd_name,
    std::initializer_list<std::string_view> allowed,
    bool ignore_cmd_key,
    MtkErrorCode& out_code,
    std::string& out_msg)
{
    for (const auto& [k, v] : obj) {
        (void)v;
        if (ignore_cmd_key && k == "cmd") {
            continue;
        }
        if (!is_known_key(k, allowed)) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Unknown field '" + k + "' in command '" + std::string(cmd_name) + "'");
        }
    }
    return true;
}

bool apply_json_command_object(
    const mitaka::core::JsonObject& cmd_obj,
    MtkMutableState& state,
    int depth,
    size_t& executed_count,
    MtkErrorCode& out_code,
    std::string& out_msg);

bool apply_json_command_array(
    const mitaka::core::JsonArray& arr,
    MtkMutableState& state,
    int depth,
    size_t& executed_count,
    MtkErrorCode& out_code,
    std::string& out_msg)
{
    if (depth > kMaxBatchDepth) {
        return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                            "Batch command nesting depth exceeded maximum limit");
    }
    if (arr.empty()) {
        return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                            "Batch command array must not be empty");
    }
    for (size_t i = 0; i < arr.size(); ++i) {
        if (executed_count >= kMaxBatchCommands) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "Batch command count exceeded maximum limit (256)");
        }
        if (!arr[i].is_object()) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Batch command entry at index " + std::to_string(i) + " must be a JSON object");
        }
        if (!apply_json_command_object(arr[i].as_object(), state, depth + 1, executed_count, out_code, out_msg)) {
            return false;
        }
    }
    return true;
}

bool apply_json_command_object(
    const mitaka::core::JsonObject& cmd_obj,
    MtkMutableState& state,
    int depth,
    size_t& executed_count,
    MtkErrorCode& out_code,
    std::string& out_msg)
{
    auto cmd_it = cmd_obj.find("cmd");
    if (cmd_it == cmd_obj.end() || !cmd_it->second.is_string()) {
        return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                            "Command object must contain string field 'cmd'");
    }
    const std::string& cmd = cmd_it->second.as_string();

    const mitaka::core::JsonObject* args = &cmd_obj;
    bool args_is_root = true;

    auto params_it = cmd_obj.find("params");
    if (params_it != cmd_obj.end()) {
        if (!params_it->second.is_object()) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Field 'params' must be a JSON object");
        }
        for (const auto& [k, v] : cmd_obj) {
            (void)v;
            if (k != "cmd" && k != "params") {
                return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                    "Unexpected field '" + k + "' alongside 'params' in command '" + cmd + "'");
            }
        }
        args = &params_it->second.as_object();
        args_is_root = false;
    }

    auto find_arg = [args](const std::string& key) -> const mitaka::core::JsonValue* {
        auto it = args->find(key);
        return (it != args->end()) ? &it->second : nullptr;
    };

    if (cmd == "batch") {
        if (!validate_allowed_keys(*args, cmd, {"commands"}, args_is_root, out_code, out_msg)) {
            return false;
        }
        const auto* commands = find_arg("commands");
        if (commands == nullptr || !commands->is_array()) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command 'batch' requires array field 'commands'");
        }
        return apply_json_command_array(commands->as_array(), state, depth, executed_count, out_code, out_msg);
    }

    if (executed_count >= kMaxBatchCommands) {
        return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                            "Batch command count exceeded maximum limit (256)");
    }
    ++executed_count;

    if (cmd == "set_projection_mode") {
        if (!validate_allowed_keys(*args, cmd, {"mode"}, args_is_root, out_code, out_msg)) {
            return false;
        }
        const auto* mode_val = find_arg("mode");
        if (mode_val == nullptr) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command 'set_projection_mode' requires field 'mode'");
        }
        if (mode_val->is_string()) {
            const std::string& s = mode_val->as_string();
            if (s == "perspective") {
                state.projection_mode = MTK_PROJ_PERSPECTIVE;
            } else if (s == "dome_fisheye") {
                state.projection_mode = MTK_PROJ_DOME_FISHEYE;
            } else if (s == "dome_warped") {
                state.projection_mode = MTK_PROJ_DOME_WARPED;
            } else {
                return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                    "Invalid projection mode string '" + s +
                                    "' (expected 'perspective', 'dome_fisheye', or 'dome_warped')");
            }
            return true;
        }
        int32_t mode_int = 0;
        if (!parse_json_strict_int32(*mode_val, "mode", mode_int, out_code, out_msg)) {
            return false;
        }
        switch (mode_int) {
            case MTK_PROJ_PERSPECTIVE:
            case MTK_PROJ_DOME_FISHEYE:
            case MTK_PROJ_DOME_WARPED:
                state.projection_mode = static_cast<MtkProjectionMode>(mode_int);
                return true;
            default:
                return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                    "Projection mode out of range (expected 0, 1, or 2)");
        }
    }

    if (cmd == "set_layer_flags") {
        if (!validate_allowed_keys(
                *args, cmd,
                {"constellation_lines", "constellation_bounds", "constellation_labels", "constellation_art",
                 "eq_grid", "az_grid", "ecliptic_line", "atmosphere", "milky_way", "landscape"},
                args_is_root, out_code, out_msg)) {
            return false;
        }
        struct FlagField {
            const char* name;
            uint8_t MtkLayerFlags::* member;
        };
        constexpr FlagField kFlagFields[] = {
            {"constellation_lines",  &MtkLayerFlags::constellation_lines},
            {"constellation_bounds", &MtkLayerFlags::constellation_bounds},
            {"constellation_labels", &MtkLayerFlags::constellation_labels},
            {"constellation_art",    &MtkLayerFlags::constellation_art},
            {"eq_grid",              &MtkLayerFlags::eq_grid},
            {"az_grid",              &MtkLayerFlags::az_grid},
            {"ecliptic_line",        &MtkLayerFlags::ecliptic_line},
            {"atmosphere",           &MtkLayerFlags::atmosphere},
            {"milky_way",            &MtkLayerFlags::milky_way},
            {"landscape",            &MtkLayerFlags::landscape},
        };
        size_t updated = 0;
        for (const auto& f : kFlagFields) {
            if (const auto* val = find_arg(f.name); val != nullptr) {
                uint8_t flag = 0u;
                if (!parse_json_bool_or_01(*val, f.name, flag, out_code, out_msg)) {
                    return false;
                }
                state.layer_flags.*(f.member) = flag;
                ++updated;
            }
        }
        if (updated == 0) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command 'set_layer_flags' requires at least one layer flag field");
        }
        return true;
    }

    if (cmd == "set_observer") {
        if (!validate_allowed_keys(*args, cmd, {"lat_deg", "lon_deg", "alt_m"}, args_is_root, out_code, out_msg)) {
            return false;
        }
        const auto* lat_v = find_arg("lat_deg");
        const auto* lon_v = find_arg("lon_deg");
        if (lat_v == nullptr || lon_v == nullptr) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command 'set_observer' requires 'lat_deg' and 'lon_deg'");
        }
        double lat = 0.0;
        double lon = 0.0;
        double alt = state.observer_alt_m;
        if (!parse_json_finite_double(*lat_v, "lat_deg", lat, out_code, out_msg) ||
            !parse_json_finite_double(*lon_v, "lon_deg", lon, out_code, out_msg)) {
            return false;
        }
        if (const auto* alt_v = find_arg("alt_m"); alt_v != nullptr) {
            if (!parse_json_finite_double(*alt_v, "alt_m", alt, out_code, out_msg)) {
                return false;
            }
        }
        if (lat < -90.0 || lat > 90.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "Observer lat_deg must be in range [-90.0, 90.0]");
        }
        if (lon < -180.0 || lon > 180.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "Observer lon_deg must be in range [-180.0, 180.0]");
        }
        if (alt < -500.0 || alt > 100000.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "Observer alt_m must be in range [-500.0, 100000.0]");
        }
        state.observer_lat_deg = lat;
        state.observer_lon_deg = lon;
        state.observer_alt_m = alt;
        return true;
    }

    if (cmd == "set_jd") {
        if (!validate_allowed_keys(*args, cmd, {"jd_utc", "jd"}, args_is_root, out_code, out_msg)) {
            return false;
        }
        const auto* jd_utc_v = find_arg("jd_utc");
        const auto* jd_v = find_arg("jd");
        if (jd_utc_v == nullptr && jd_v == nullptr) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command 'set_jd' requires 'jd_utc' (or 'jd')");
        }
        double jd = 0.0;
        if (jd_utc_v != nullptr && jd_v != nullptr) {
            double a = 0.0, b = 0.0;
            if (!parse_json_finite_double(*jd_utc_v, "jd_utc", a, out_code, out_msg) ||
                !parse_json_finite_double(*jd_v, "jd", b, out_code, out_msg)) {
                return false;
            }
            if (a != b) {
                return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                    "Conflicting values for 'jd_utc' and 'jd'");
            }
            jd = a;
        } else if (jd_utc_v != nullptr) {
            if (!parse_json_finite_double(*jd_utc_v, "jd_utc", jd, out_code, out_msg)) {
                return false;
            }
        } else {
            if (!parse_json_finite_double(*jd_v, "jd", jd, out_code, out_msg)) {
                return false;
            }
        }
        state.jd_utc = jd;
        return true;
    }

    if (cmd == "set_bortle_scale") {
        if (!validate_allowed_keys(
                *args, cmd, {"bortle_level", "bortle_scale", "bortle"},
                args_is_root, out_code, out_msg)) {
            return false;
        }
        const char* used_key = nullptr;
        const mitaka::core::JsonValue* val = nullptr;
        size_t key_count = 0;
        for (const char* k : {"bortle_level", "bortle_scale", "bortle"}) {
            if (const auto* candidate = find_arg(k); candidate != nullptr) {
                used_key = k;
                val = candidate;
                ++key_count;
            }
        }
        if (key_count == 0 || val == nullptr) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command 'set_bortle_scale' requires 'bortle_level' (or 'bortle_scale'/'bortle')");
        }
        if (key_count > 1) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Specify only one of 'bortle_level', 'bortle_scale', or 'bortle'");
        }
        double level = 0.0;
        if (!parse_json_finite_double(*val, used_key, level, out_code, out_msg)) {
            return false;
        }
        const float flevel = static_cast<float>(level);
        if (!std::isfinite(flevel) || flevel < 1.0f || flevel > 9.0f) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "bortle_level must be finite and in range [1.0, 9.0]");
        }
        state.bortle_scale = flevel;
        return true;
    }

    if (cmd == "set_dome_config") {
        if (!validate_allowed_keys(
                *args, cmd,
                {"fov_deg", "tilt_deg", "center_x", "center_y", "output_width", "output_height"},
                args_is_root, out_code, out_msg)) {
            return false;
        }
        MtkDomeConfig cfg = state.dome_config;
        size_t updated = 0;
        if (const auto* v = find_arg("fov_deg"); v != nullptr) {
            if (!parse_json_finite_double(*v, "fov_deg", cfg.fov_deg, out_code, out_msg)) { return false; }
            ++updated;
        }
        if (const auto* v = find_arg("tilt_deg"); v != nullptr) {
            if (!parse_json_finite_double(*v, "tilt_deg", cfg.tilt_deg, out_code, out_msg)) { return false; }
            ++updated;
        }
        if (const auto* v = find_arg("center_x"); v != nullptr) {
            if (!parse_json_finite_double(*v, "center_x", cfg.center_x, out_code, out_msg)) { return false; }
            ++updated;
        }
        if (const auto* v = find_arg("center_y"); v != nullptr) {
            if (!parse_json_finite_double(*v, "center_y", cfg.center_y, out_code, out_msg)) { return false; }
            ++updated;
        }
        if (const auto* v = find_arg("output_width"); v != nullptr) {
            if (!parse_json_strict_int32(*v, "output_width", cfg.output_width, out_code, out_msg)) { return false; }
            ++updated;
        }
        if (const auto* v = find_arg("output_height"); v != nullptr) {
            if (!parse_json_strict_int32(*v, "output_height", cfg.output_height, out_code, out_msg)) { return false; }
            ++updated;
        }
        if (updated == 0) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command 'set_dome_config' requires at least one dome config field");
        }
        if (cfg.fov_deg <= 0.0 || cfg.fov_deg > 360.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "MtkDomeConfig.fov_deg must be in range (0, 360]");
        }
        if (cfg.tilt_deg < -90.0 || cfg.tilt_deg > 90.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "MtkDomeConfig.tilt_deg must be in range [-90, 90]");
        }
        if (cfg.center_x < -1.0 || cfg.center_x > 1.0 || cfg.center_y < -1.0 || cfg.center_y > 1.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "MtkDomeConfig.center_x and center_y must be in range [-1.0, 1.0]");
        }
        if (cfg.output_width <= 0 || cfg.output_height <= 0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "MtkDomeConfig.output_width and output_height must be > 0");
        }
        state.dome_config = cfg;
        return true;
    }

    if (cmd == "set_camera_look_at" || cmd == "set_camera") {
        if (!validate_allowed_keys(*args, cmd, {"az_deg", "alt_deg", "fov_deg"}, args_is_root, out_code, out_msg)) {
            return false;
        }
        double az = state.camera_az_deg;
        double alt = state.camera_alt_deg;
        double fov = state.camera_fov_deg;
        size_t updated = 0;
        if (const auto* v = find_arg("az_deg"); v != nullptr) {
            if (!parse_json_finite_double(*v, "az_deg", az, out_code, out_msg)) { return false; }
            ++updated;
        }
        if (const auto* v = find_arg("alt_deg"); v != nullptr) {
            if (!parse_json_finite_double(*v, "alt_deg", alt, out_code, out_msg)) { return false; }
            ++updated;
        }
        if (const auto* v = find_arg("fov_deg"); v != nullptr) {
            if (!parse_json_finite_double(*v, "fov_deg", fov, out_code, out_msg)) { return false; }
            ++updated;
        }
        if (updated == 0) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command '" + cmd + "' requires at least one of 'az_deg', 'alt_deg', or 'fov_deg'");
        }
        if (alt < -90.0 || alt > 90.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "Camera alt_deg must be in range [-90.0, 90.0]");
        }
        if (fov <= 0.0 || fov >= 180.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "Camera fov_deg must be in range (0.0, 180.0)");
        }
        state.camera_az_deg = normalize_azimuth_deg(az);
        state.camera_alt_deg = alt;
        state.camera_fov_deg = fov;
        return true;
    }

    if (cmd == "set_pointer") {
        if (!validate_allowed_keys(*args, cmd, {"visible", "norm_x", "norm_y"}, args_is_root, out_code, out_msg)) {
            return false;
        }
        const auto* vis_v = find_arg("visible");
        if (vis_v == nullptr) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command 'set_pointer' requires field 'visible'");
        }
        uint8_t visible = 0u;
        if (!parse_json_bool_or_01(*vis_v, "visible", visible, out_code, out_msg)) {
            return false;
        }
        double nx = state.pointer_norm_x;
        double ny = state.pointer_norm_y;
        if (const auto* v = find_arg("norm_x"); v != nullptr) {
            if (!parse_json_finite_double(*v, "norm_x", nx, out_code, out_msg)) { return false; }
        }
        if (const auto* v = find_arg("norm_y"); v != nullptr) {
            if (!parse_json_finite_double(*v, "norm_y", ny, out_code, out_msg)) { return false; }
        }
        if (nx < -1.0 || nx > 1.0 || ny < -1.0 || ny > 1.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "Pointer norm_x and norm_y must be in range [-1.0, 1.0]");
        }
        state.pointer_visible = visible;
        state.pointer_norm_x = nx;
        state.pointer_norm_y = ny;
        return true;
    }

    if (cmd == "step_frame") {
        if (!validate_allowed_keys(*args, cmd, {"dt_sec"}, args_is_root, out_code, out_msg)) {
            return false;
        }
        const auto* dt_v = find_arg("dt_sec");
        if (dt_v == nullptr) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Command 'step_frame' requires field 'dt_sec'");
        }
        double dt = 0.0;
        if (!parse_json_finite_double(*dt_v, "dt_sec", dt, out_code, out_msg)) {
            return false;
        }
        if (dt < 0.0) {
            return set_json_err(out_code, out_msg, MTK_ERR_OUT_OF_RANGE,
                                "dt_sec must be finite and >= 0.0");
        }
        state.jd_utc += dt / 86400.0;
        state.frame_count += 1u;
        state.accumulated_dt_sec += dt;
        return true;
    }

    return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                        "Unknown JSON command: " + cmd);
}

bool apply_json_root(
    const mitaka::core::JsonValue& root,
    MtkMutableState& state,
    MtkErrorCode& out_code,
    std::string& out_msg)
{
    size_t executed_count = 0;
    if (root.is_array()) {
        return apply_json_command_array(root.as_array(), state, 0, executed_count, out_code, out_msg);
    }
    if (!root.is_object()) {
        return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                            "Root JSON value must be a command object or an array of command objects");
    }
    const auto& obj = root.as_object();
    if (obj.find("cmd") == obj.end() && obj.find("commands") != obj.end()) {
        if (!validate_allowed_keys(obj, "batch", {"commands"}, false, out_code, out_msg)) {
            return false;
        }
        const auto& cmds = obj.at("commands");
        if (!cmds.is_array()) {
            return set_json_err(out_code, out_msg, MTK_ERR_INVALID_ARGUMENT,
                                "Field 'commands' must be a JSON array");
        }
        return apply_json_command_array(cmds.as_array(), state, 0, executed_count, out_code, out_msg);
    }
    return apply_json_command_object(obj, state, 0, executed_count, out_code, out_msg);
}

} // namespace

struct MtkHandle {
    mutable std::mutex mutex;
    std::string data_root;
    std::string astro_commons_path;
    MtkMutableState state;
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
                handle->state.layer_flags.constellation_lines = 0u;
            }
            if (!handle->astro_bundle.boundaries_loaded) {
                handle->state.layer_flags.constellation_bounds = 0u;
            }
            if (!loaded_ok) {
                handle->last_error = load_err;
                set_tls_error(load_err.c_str());
            } else {
                clear_error(handle->last_error);
            }
        } else {
            /* SPEC_v2 Section 2.2: safely disable constellation layers when path is omitted */
            handle->state.layer_flags.constellation_lines = 0u;
            handle->state.layer_flags.constellation_bounds = 0u;
            const std::string msg = "astro_commons_path is NULL or empty (constellation layers disabled)";
            handle->last_error = msg;
            set_tls_error(msg.c_str());
        }

#ifdef MITAKA_CORE_LINK_LEGACY
        sync_projection_mode_to_legacy(handle->state.projection_mode);
        sync_layer_flags_to_legacy(handle->state.layer_flags);
        change_time_JD(handle->state.jd_utc);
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
                handle->state.projection_mode = mode;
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

        handle->state.dome_config = *config;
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

        handle->state.layer_flags = normalized;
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

        handle->state.observer_lat_deg = lat_deg;
        handle->state.observer_lon_deg = lon_deg;
        handle->state.observer_alt_m = alt_m;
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

        handle->state.jd_utc = jd_utc;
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

        handle->state.bortle_scale = bortle_level;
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
        handle->state.jd_utc += dt_sec / 86400.0;
        handle->state.frame_count += 1u;
        handle->state.accumulated_dt_sec += dt_sec;
#ifdef MITAKA_CORE_LINK_LEGACY
        change_time_JD(handle->state.jd_utc);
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

        handle->state.camera_az_deg = normalize_azimuth_deg(az_deg);
        handle->state.camera_alt_deg = alt_deg;
        handle->state.camera_fov_deg = fov_deg;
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

        handle->state.pointer_visible = to_bool_flag(visible);
        handle->state.pointer_norm_x = norm_x;
        handle->state.pointer_norm_y = norm_y;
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

        mitaka::core::JsonValue root;
        std::string parse_err;
        if (!mitaka::core::parse_json(json_cmd, "json_cmd", root, parse_err)) {
            return fail(handle->last_error, MTK_ERR_INVALID_ARGUMENT,
                        "Invalid JSON: " + parse_err);
        }

        MtkMutableState staged = handle->state;
        MtkErrorCode err_code = MTK_OK;
        std::string err_msg;
        if (!apply_json_root(root, staged, err_code, err_msg)) {
            return fail(handle->last_error, err_code, err_msg);
        }

        handle->state = staged;
#ifdef MITAKA_CORE_LINK_LEGACY
        sync_projection_mode_to_legacy(handle->state.projection_mode);
        sync_layer_flags_to_legacy(handle->state.layer_flags);
        change_time_JD(handle->state.jd_utc);
#endif
        clear_error(handle->last_error);
        return static_cast<int32_t>(MTK_OK);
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
        if (handle->state.projection_mode == MTK_PROJ_DOME_WARPED) {
            return fail(handle->last_error, MTK_ERR_NOT_CONNECTED,
                        "mtk_render_rgba8 for MTK_PROJ_DOME_WARPED is not connected yet (Phase 4: warp mesh rendering pending)");
        }

        const double step_deg = mitaka::core::recommended_max_step_deg(
            handle->state.projection_mode, handle->state.camera_fov_deg);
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
        params.projection_mode  = handle->state.projection_mode;
        params.dome_config      = handle->state.dome_config;
        params.layer_flags      = handle->state.layer_flags;
        params.observer_lat_deg = handle->state.observer_lat_deg;
        params.observer_lon_deg = handle->state.observer_lon_deg;
        params.jd_utc           = handle->state.jd_utc;
        params.camera_az_deg    = handle->state.camera_az_deg;
        params.camera_alt_deg   = handle->state.camera_alt_deg;
        params.camera_fov_deg   = handle->state.camera_fov_deg;
        params.pointer_visible  = handle->state.pointer_visible;
        params.pointer_norm_x   = handle->state.pointer_norm_x;
        params.pointer_norm_y   = handle->state.pointer_norm_y;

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

        out_snapshot->projection_mode    = handle->state.projection_mode;
        out_snapshot->dome_config        = handle->state.dome_config;
        out_snapshot->layer_flags        = handle->state.layer_flags;
        out_snapshot->observer_lat_deg   = handle->state.observer_lat_deg;
        out_snapshot->observer_lon_deg   = handle->state.observer_lon_deg;
        out_snapshot->observer_alt_m     = handle->state.observer_alt_m;
        out_snapshot->jd_utc             = handle->state.jd_utc;
        out_snapshot->bortle_scale       = handle->state.bortle_scale;
        out_snapshot->camera_az_deg      = handle->state.camera_az_deg;
        out_snapshot->camera_alt_deg     = handle->state.camera_alt_deg;
        out_snapshot->camera_fov_deg     = handle->state.camera_fov_deg;
        out_snapshot->pointer_visible    = handle->state.pointer_visible;
        out_snapshot->pointer_norm_x     = handle->state.pointer_norm_x;
        out_snapshot->pointer_norm_y     = handle->state.pointer_norm_y;
        out_snapshot->frame_count        = handle->state.frame_count;
        out_snapshot->accumulated_dt_sec = handle->state.accumulated_dt_sec;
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
