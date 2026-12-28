# SPEC_v2.md — Mitaka_new 次期アップデート仕様書（WinUI 3 / .NET 11 / 全天周・PC両対応）

- **ベースリポジトリ**: `ehjivh/mitaka_new`（C++ / OpenGL コア資産を継承）
- **星座線データソース**: `https://github.com/ehjivh/Astro_Commons`
- **UI / アプリケーション層**: WinUI 3 + .NET 11（Windows x64 / ARM64 対応）
- **ターゲット表示環境**: 全天周ドーム投影（魚眼ドームマスター／マルチプロジェクション）および PC モニター（平面ビュー）の両対応
- **開発・実装ワークフロー**: Meta Muse（アーキテクチャ設計・ADR作成・差分レビュー）＋ Antigravity（自律コード生成・ビルド・テスト実行）

---

## 1. 全体アーキテクチャ（C-ABI 境界分離）

既存の `Mitaka/` および `common/` 配下の天文計算・描画資産をネイティブライブラリ（`MitakaCore.dll`）として切り出し、UI・ウィンドウ管理・状態制御を WinUI 3 + .NET 11 側へ分離する。これにより、既存の C++ 数値計算・OpenGL 描画資産を温存しつつ、モダンな Windows UI とマルチディスプレイ投影制御を実現する。

```text
[Meta Muse]  ── 設計書・ADR・スキーマ確定 ──┐
                                              ▼
[Antigravity] ── 自律実装・ビルド・回帰試験 ── [Repo: ehjivh/mitaka_new]
                                                ├── native/MitakaCore/    (C++20 / OpenGL / C-ABI)
                                                ├── external/Astro_Commons/ (git submodule / vendored)
                                                └── ui/MitakaWinUI/       (WinUI 3 / .NET 11 / SwapChainPanel)
```

### 1.1 レイヤ責務

- Native Core (MitakaCore.dll):
  - 既存の天文計算・座標変換・大気散乱・日食・惑星リング・太陽系小天体・探査機描画モジュールの継承・拡張。
  - ehjivh/Astro_Commons 由来の星座線・星座境界・ラベルデータの読み込みと空間インデックス化。
  - オフスクリーン／スワップチェーン描画（平面透視投影・正距方位図法ドームマスター・チルト/オフセット・マルチプロジェクター用ワーピング＆エッジブレンディング）。
  - extern "C" による純粋な C-ABI エクスポート（P/Invoke 呼び出し、フレーム同期、エラー文字列および状態スナップショット取得）。
- UI / Control Layer (MitakaWinUI, .NET 11 + WinUI 3):
  - SwapChainPanel（または D3D11 / OpenGL 共有サーフェス WGL_NV_DX_interop）を用いた低遅延・高フレームレート映像表示。
  - 投影モードの即時切替（PCモニター平面ビュー / 全天周ドームマスター / デュアルスクリーン分離コンソール）。
  - 時刻・観測地（緯度・経度・標高）・光害レベル・天体カタログ表示・星座線レイヤー・演出キュー／シナリオ再生の操作 UI。
  - 外部連携（TCP/UDP コマンド送受信、プリセット JSON の保存・読込）。

## 2. 星座線データ連携仕様（ehjivh/Astro_Commons）

### 2.1 取り込みとビルド時統合方針

- https://github.com/ehjivh/Astro_Commons をリポジトリ配下（external/Astro_Commons/、または同期ビルド成果物 assets/astro_commons/）へ配置する。
- Antigravity 事前検証タスク（実装前必須ステップ）:
  - リポジトリ同梱のライセンス（CC BY 4.0 等の表示要件）を確認し、ビルド成果物の licenses/ ディレクトリへ自動コピーする CMake ルールを追加する。
  - 収録データフォーマット（JSON / CSV / DAT 等）、座標基準（ICRS / J2000.0 赤経・赤緯、または HIP / HD カタログ ID 参照）、線分頂点配列の欠損・重複・赤経 0h/24h 境界跨ぎを検査する検証スクリプトを作成する。
  - 現行 Mitaka/mtk_constellation.cpp の内部データ構造へ変換・ロードする正規化ローダ（またはビルド時コンバータ）を実装する。

### 2.2 描画および投影整合要件

- レイヤー独立制御: 星座線（Astro_Commons 準拠）、IAU 星座境界線、星座名・恒星固有名ラベル、星座絵（任意オーバーレイ）をそれぞれ独立した表示フラグ・透明度で制御可能にする。
- 大円補間（球面 SLERP 分割）: PC モニター（広角透視投影）と全天周ドーム（正距方位図法・チルト適用）の双方において、長大な星座線が直線補間によって歪んだり天頂付近で破綻したりするのを防ぐため、球面上の大円に沿って適応分割描画を行う。
- フォールバックと耐障害性: Astro_Commons データの欠損やパース失敗時は詳細ログを mtk_last_error() に記録しつつ、星座線レイヤーのみ安全に無効化してアプリケーション全体の継続動作を保証する。

## 3. 最新版同等機能およびプラネタリウム機能要件

### 3.1 最新版同等機能へのアップデート（Core & Catalog）

- 恒星・銀河・系外惑星カタログ刷新:
  - Gaia DR3（および Hipparcos 補完）に対応した固有運動・年周視差・色指数データのローダ拡張（mtk_stars.cpp / mtk_stars_2.cpp）。
  - 最新版の系外惑星カタログ（NASA Exoplanet Archive 準拠）およびハビタブルゾーン表示の追加。
  - 近傍銀河・大規模構造（SDSS / 2MASS / Cosmicflows 最新版）データの読み込み対応（mtk_nearby_galaxies.cpp / mtk_galaxies.cpp）。
- 太陽系小天体・探査機データの最新化:
  - MPC / JPL Horizons 準拠の最新軌道要素フォーマットへの対応（mtk_orbital_element.cpp / mtk_minor_planets.cpp）。
  - 近年の惑星探査機（はやぶさ2拡張ミッション、OSIRIS-REx、JUICE、Europa Clipper、James Webb 宇宙望遠鏡等）の軌道および 3D モデル（.obj / .3ds）対応（mtk_spacecraft.cpp / mtk_spacecraft_model.cpp）。
  - 準惑星・太陽系外縁天体（TNO）の最新分類と高解像度テクスチャの反映。
- 描画品質・外部連携のモダナイズ:
  - 高 DPI（4K / 8K）ディスプレイおよび高解像度ドームマスターでのフォントスケーリング・アンチエイリアス最適化（mtk_font.cpp / gl_bmp_font.cpp）。
  - 大気散乱・日食・惑星リングの影計算精度の向上（mtk_atmosphere.cpp / mtk_eclipse.cpp / mtk_planetary_ring.cpp）。
  - 外部制御ソケット（mtk_tcp.cpp / tcp_udp.cpp）の JSON コマンドプロトコル拡張。

### 3.2 プラネタリウム・全天周ドーム機能要件

- 精密な地上星空シミュレーション:
  - 観測地の緯度・経度・標高の任意指定および主要観測地プリセット（mtk_location.cpp / mtk_places.cpp）。
  - 恒星時・均時差・歳差・章動・光行差・大気差（地平線付近の屈折補正）を考慮した高精度な地平座標変換（common/astro/astrometry.cpp / cele_mech.cpp）。
  - 日周運動・年周運動のシーク再生（1時間送り、1日送り、任意日時ジャンプ、加減速アニメーション）。
  - 座標グリッド・基準線（地平座標、赤道座標、黄道座標、子午線、天の赤道、黄道、白道、天頂・天底マーカー、市民/航海/天文薄明ライン）の個別表示と透過度調整。
  - パノラマ地平線（360度地上風景）のカスタム画像差し替えと高度連動フェード、およびボートルスケール相当の光害レベル・限界等級・天の川コントラストのリアルタイム調整。
- 全天周ドームマスター・マルチプロジェクション:
  - 正距方位図法（魚眼ドームマスター：投影視野角 180° / 210° / 230° 等の任意指定、ドーム傾斜チルト角、中心オフセット XY、クロップ）のリアルタイムレンダリング（mtk_dome_master.cpp）。
  - 複数台プロジェクター投影向けの幾何学歪み補正（ワーピングメッシュ読み込み）およびエッジブレンディング。
  - 2K / 4K / 8K 正方形ドームマスター解像度での連番画像（PNG / TIFF）書き出しおよび動画エンコード出力（mtk_movie.cpp / mtk_save_image.cpp）。
- 解説・演出（プレゼンテーション）機能:
  - カメラ遷移、時刻、表示スイッチ（mtk_switches.h）、フェードを時系列で制御する外部シナリオ（JSON）の読み込み・再生・チャプタースキップ。
  - 解説者用の仮想レーザーポインター表示（PC画面・ドーム座標連動）および指定天体・星座のハイライト強調（サークル・拡大ワイプ）。
  - 投影用ウィンドウ（ドームマスター全画面）と解説者用操作コンソール（WinUI 3 プレビュー＋制御パネル）のデュアルスクリーン分離出力。

## 4. C-ABI インターフェース仕様案（native/MitakaCore/include/mitaka_c_api.h）

WinUI 3（.NET 11）から安全に呼び出すため、C++ の例外・STL 型・Win32 ウィンドウハンドル依存を遮断した C-ABI を定義する。

```c
#pragma once
#include <stdint.h>

#ifdef _WIN32
  #ifdef MITAKACORE_EXPORTS
    #define MTK_API __declspec(dllexport)
  #else
    #define MTK_API __declspec(dllimport)
  #endif
#else
  #define MTK_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MtkHandle MtkHandle;

typedef enum MtkProjectionMode {
    MTK_PROJ_PERSPECTIVE  = 0,  // PCモニター（平面透視投影）
    MTK_PROJ_DOME_FISHEYE = 1,  // 全天周ドームマスター（正距方位図法）
    MTK_PROJ_DOME_WARPED  = 2   // マルチプロジェクター歪み補正・ブレンディング
} MtkProjectionMode;

typedef struct MtkDomeConfig {
    double fov_deg;             // 投影視野角（例: 180.0, 210.0）
    double tilt_deg;            // ドーム傾斜角（度）
    double center_x;            // 正規化中心オフセット X (-1.0 .. 1.0)
    double center_y;            // 正規化中心オフセット Y (-1.0 .. 1.0)
    int32_t output_width;       // 出力解像度幅（px）
    int32_t output_height;      // 出力解像度高さ（px）
} MtkDomeConfig;

typedef struct MtkLayerFlags {
    uint8_t constellation_lines;   // Astro_Commons 星座線
    uint8_t constellation_bounds;  // 星座境界線
    uint8_t constellation_labels;  // 星座名ラベル
    uint8_t constellation_art;     // 星座絵オーバーレイ
    uint8_t eq_grid;               // 赤道座標グリッド
    uint8_t az_grid;               // 地平座標グリッド
    uint8_t ecliptic_line;         // 黄道・白道ライン
    uint8_t atmosphere;            // 大気散乱・薄明表現
    uint8_t milky_way;             // 天の川描画
    uint8_t landscape;             // 地上パノラマ風景
} MtkLayerFlags;

// ライフサイクル管理
MTK_API MtkHandle* mtk_create(const char* data_root, const char* astro_commons_path);
MTK_API void mtk_destroy(MtkHandle* handle);

// 投影・ドーム設定
MTK_API int32_t mtk_set_projection_mode(MtkHandle* handle, MtkProjectionMode mode);
MTK_API int32_t mtk_set_dome_config(MtkHandle* handle, const MtkDomeConfig* config);
MTK_API int32_t mtk_load_warp_mesh(MtkHandle* handle, const char* mesh_file_path);

// 天文・プラネタリウム状態制御
MTK_API int32_t mtk_set_layer_flags(MtkHandle* handle, const MtkLayerFlags* flags);
MTK_API int32_t mtk_set_observer(MtkHandle* handle, double lat_deg, double lon_deg, double alt_m);
MTK_API int32_t mtk_set_jd(MtkHandle* handle, double jd_utc);
MTK_API int32_t mtk_set_bortle_scale(MtkHandle* handle, float bortle_level);
MTK_API int32_t mtk_step_frame(MtkHandle* handle, double dt_sec);

// カメラ・ポインター・コマンド実行
MTK_API int32_t mtk_set_camera_look_at(MtkHandle* handle, double az_deg, double alt_deg, double fov_deg);
MTK_API int32_t mtk_set_pointer(MtkHandle* handle, uint8_t visible, double norm_x, double norm_y);
MTK_API int32_t mtk_exec_json_command(MtkHandle* handle, const char* json_cmd);

// 描画出力（RGBA8 バッファまたは共有テクスチャ連携）
MTK_API int32_t mtk_render_rgba8(MtkHandle* handle, uint8_t* out_rgba, int32_t width, int32_t height);
MTK_API const char* mtk_last_error(MtkHandle* handle);

#ifdef __cplusplus
}
#endif
```

## 5. WinUI 3 + .NET 11 実装方針と互換性ガード

### 5.1 プロジェクト構成とビルド設定

- ソリューション構成 (MitakaNext.sln):
  - native/MitakaCore: CMake ビルドによる C++20 共有ライブラリ（MitakaCore.dll）。既存の vcpkg.json 依存関係を継承。
  - ui/MitakaWinUI/MitakaWinUI.csproj: Microsoft.WindowsAppSDK（WinUI 3）および .NET 11（net11.0-windows10.0.26100.0 等）をターゲットとするデスクトップアプリ。
- TFM（TargetFramework）互換性ガード:
  - Antigravity のビルド実行環境に .NET 11 Preview / SDK が未導入の場合でも CI やローカル検証が停止しないよう、Directory.Build.props にて <TargetFramework> を環境変数または MSBuild プロパティ（デフォルト net11.0-windows10.0.26100.0、フォールバック指定可能）でオーバーライド可能にする。
- スレッドモデルと P/Invoke:
  - [LibraryImport("MitakaCore.dll")] によるソースジェネレータベースの高速 P/Invoke を採用。
  - OpenGL コンテキストのスレッドアフィニティを厳守するため、専用のレンダリングスレッド（RenderLoopWorker）を 1 本立て、WinUI 3 の UI スレッドからはイミュータブルな状態コマンドキュー経由でパラメーターを更新する。

### 5.2 ウィンドウ・画面構成

- MainWindow（操作・プレビューコンソール）:
  - 中央ビュー: SwapChainPanel によるリアルタイム星図・ドームマスタープレビュー（マウス／タッチによる視点パン・ズーム、仮想ポインター操作）。
  - トップバー: 投影モード切替（PC平面 / ドーム魚眼 / ワーピング）、日時・ユリウス日（JD）表示と時間進行速度コントローラ、FPS・GPU 負荷インジケータ。
  - 左ドロワー（天文・プラネタリウム設定）: 観測地（緯度・経度・標高・都市プリセット）、光害（ボートルスケール）、Astro_Commons 星座線・境界・ラベル・座標グリッド・パノラマ地平線の各トグルと透明度スライダー。
  - ボトムドロワー（演出・キュー管理）: シナリオ JSON 再生・チャプタージャンプ、カメラプリセット、ドームマスター静止画／動画キャプチャ制御。
- DomeOutputWindow（全天周プロジェクター送出専用ウィンドウ）:
  - セカンダリディスプレイ（プロジェクター出力先）へボーダーレス全画面で配置可能な専用ウィンドウ。UI オーバーレイを一切排除し、ピュアなドームマスター映像のみをフルフレームレートで送出する。

## 6. Antigravity 自律実装フェーズと完了基準

| Phase | 対象領域・成果物 | 完了条件（Acceptance Criteria） |
|---|---|---|
| Phase 1: 基盤整備・Astro_Commons 検証 | external/Astro_Commons 取り込み、データ検証スクリプト、ライセンス同梱ルール、mitaka_c_api.h 定義 | 星座線データの欠損・境界検査テストが全件パスし、licenses/ への自動配置が CMake で動作すること |
| Phase 2: MitakaCore.dll 構築・星座線描画 | CMake ターゲット再編、MitakaCore.dll ビルド、大円補間対応の Astro_Commons 星座線レンダラ実装 | PC平面投影・魚眼ドームマスター投影の双方で星座線が正しく描画され、単体テストでメモリリーク・クラッシュがゼロであること |
| Phase 3: .NET 11 / WinUI 3 アプリ構築 | MitakaWinUI プロジェクト、LibraryImport ラッパ、専用レンダースレッド、MainWindow / DomeOutputWindow | UI 操作（投影切替・日時変更・観測地変更・レイヤーON/OFF）が遅延なく描画へ反映され、2画面分離出力が機能すること |
| Phase 4: 最新カタログ・ドーム校正・CI | Gaia DR3 / 最新探査機ローダ拡張、チルト/オフセット/ワーピング適用、GitHub Actions ワークフロー更新 | 4K / ドームマスター出力の回帰スクリーンショット比較テストおよび Windows CI ビルドが全通過すること |

## 7. Meta Muse へ渡す設計プロンプト（コピペ用）

あなたはシニアソフトウェアアーキテクトです。
添付の `SPEC_v2.md` およびリポジトリ `ehjivh/mitaka_new` の既存 C++ 資産、ならびに星座線データ `https://github.com/ehjivh/Astro_Commons` を前提に、自律型実装エージェント Antigravity が迷わず着手できる詳細設計パッケージを作成してください。

【出力してほしい成果物】
1. ADR（Architecture Decision Records）:
   - C++ / OpenGL コア（MitakaCore.dll）と .NET 11 / WinUI 3 の C-ABI 境界および共有サーフェス描画（SwapChainPanel）の選定理由と制約事項
   - OpenGL スレッドアフィニティを保つためのレンダースレッド設計
2. `Astro_Commons` データ変換・検証仕様:
   - 現行 `mtk_constellation.cpp` のデータ構造とのマッピング設計と、球面 SLERP 分割による星座線描画パイプライン
3. ファイル単位の実装タスクリスト（Phase 1 〜 Phase 4）:
   - 新規作成・変更対象ファイルパス、各ステップのビルド確認コマンド（CMake / dotnet build）、および回帰テスト項目
