/**************************************************************************************************
Mitaka_new — MitakaCore C-ABI Header (SPEC_v2 Section 4)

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
#include <stdint.h>

#ifdef _WIN32
  #ifdef MITAKACORE_EXPORTS
    #define MTK_API __declspec(dllexport)
  #else
    #define MTK_API __declspec(dllimport)
  #endif
#else
  #if defined(__GNUC__) && __GNUC__ >= 4
    #define MTK_API __attribute__((visibility("default")))
  #else
    #define MTK_API
  #endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MtkHandle MtkHandle;

typedef enum MtkProjectionMode {
    MTK_PROJ_PERSPECTIVE  = 0,  /* PCモニター（平面透視投影） */
    MTK_PROJ_DOME_FISHEYE = 1,  /* 全天周ドームマスター（正距方位図法） */
    MTK_PROJ_DOME_WARPED  = 2   /* マルチプロジェクター歪み補正・ブレンディング */
} MtkProjectionMode;

typedef struct MtkDomeConfig {
    double fov_deg;             /* 投影視野角（例: 180.0, 210.0） */
    double tilt_deg;            /* ドーム傾斜角（度） */
    double center_x;            /* 正規化中心オフセット X (-1.0 .. 1.0) */
    double center_y;            /* 正規化中心オフセット Y (-1.0 .. 1.0) */
    int32_t output_width;       /* 出力解像度幅（px） */
    int32_t output_height;      /* 出力解像度高さ（px） */
} MtkDomeConfig;

typedef struct MtkLayerFlags {
    uint8_t constellation_lines;   /* Astro_Commons 星座線 */
    uint8_t constellation_bounds;  /* 星座境界線 */
    uint8_t constellation_labels;  /* 星座名ラベル */
    uint8_t constellation_art;     /* 星座絵オーバーレイ */
    uint8_t eq_grid;               /* 赤道座標グリッド */
    uint8_t az_grid;               /* 地平座標グリッド */
    uint8_t ecliptic_line;         /* 黄道・白道ライン */
    uint8_t atmosphere;            /* 大気散乱・薄明表現 */
    uint8_t milky_way;             /* 天の川描画 */
    uint8_t landscape;             /* 地上パノラマ風景 */
} MtkLayerFlags;

/*
 * 拡張定義（SPEC_v2 第1.1節「エラー文字列および状態スナップショット取得」に基づく検証・UI同期用）
 * 既存の SPEC_v2 第4節の型・関数シグネチャには一切変更を加えない。
 */
typedef enum MtkErrorCode {
    MTK_OK                   =  0,
    MTK_ERR_INVALID_HANDLE   = -1,
    MTK_ERR_INVALID_ARGUMENT = -2,
    MTK_ERR_OUT_OF_RANGE     = -3,
    MTK_ERR_NOT_CONNECTED    = -4,
    MTK_ERR_IO_OR_FILE       = -5,
    MTK_ERR_INTERNAL         = -6
} MtkErrorCode;

typedef struct MtkStateSnapshot {
    MtkProjectionMode projection_mode;
    MtkDomeConfig dome_config;
    MtkLayerFlags layer_flags;
    double observer_lat_deg;
    double observer_lon_deg;
    double observer_alt_m;
    double jd_utc;
    float bortle_scale;
    double camera_az_deg;
    double camera_alt_deg;
    double camera_fov_deg;
    uint8_t pointer_visible;
    double pointer_norm_x;
    double pointer_norm_y;
    uint64_t frame_count;
    double accumulated_dt_sec;
} MtkStateSnapshot;

/* ライフサイクル管理 */
MTK_API MtkHandle* mtk_create(const char* data_root, const char* astro_commons_path);
MTK_API void mtk_destroy(MtkHandle* handle);

/* 投影・ドーム設定 */
MTK_API int32_t mtk_set_projection_mode(MtkHandle* handle, MtkProjectionMode mode);
MTK_API int32_t mtk_set_dome_config(MtkHandle* handle, const MtkDomeConfig* config);
MTK_API int32_t mtk_load_warp_mesh(MtkHandle* handle, const char* mesh_file_path);

/* 天文・プラネタリウム状態制御 */
MTK_API int32_t mtk_set_layer_flags(MtkHandle* handle, const MtkLayerFlags* flags);
MTK_API int32_t mtk_set_observer(MtkHandle* handle, double lat_deg, double lon_deg, double alt_m);
MTK_API int32_t mtk_set_jd(MtkHandle* handle, double jd_utc);
MTK_API int32_t mtk_set_bortle_scale(MtkHandle* handle, float bortle_level);
MTK_API int32_t mtk_step_frame(MtkHandle* handle, double dt_sec);

/* カメラ・ポインター・コマンド実行 */
MTK_API int32_t mtk_set_camera_look_at(MtkHandle* handle, double az_deg, double alt_deg, double fov_deg);
MTK_API int32_t mtk_set_pointer(MtkHandle* handle, uint8_t visible, double norm_x, double norm_y);
MTK_API int32_t mtk_exec_json_command(MtkHandle* handle, const char* json_cmd);

/* 描画出力（RGBA8 バッファまたは共有テクスチャ連携） */
MTK_API int32_t mtk_render_rgba8(MtkHandle* handle, uint8_t* out_rgba, int32_t width, int32_t height);
MTK_API const char* mtk_last_error(MtkHandle* handle);

/* 状態スナップショット取得（SPEC_v2 第1.1節 / 検証・UI同期用拡張） */
MTK_API int32_t mtk_get_state_snapshot(const MtkHandle* handle, MtkStateSnapshot* out_snapshot);

#ifdef __cplusplus
}
#endif
