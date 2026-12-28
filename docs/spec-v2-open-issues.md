# SPEC_v2 未確定事項・設計課題一覧（Open Issues）

更新日: 2026-12-28  
対象仕様書: [`SPEC_v2.md`](../SPEC_v2.md)（全文版: 第1〜7節）  
関連文書: [`SPEC.md`](../SPEC.md) / [`phase1-build-notes.md`](phase1-build-notes.md) / [`ADR-001`](adr/ADR-001-c-abi-and-shared-surface.md) / [`ADR-002`](adr/ADR-002-render-thread-architecture.md) / [`astro-commons-mapping.md`](astro-commons-mapping.md) / [`implementation-tasks.md`](implementation-tasks.md)

---

## 概要

`SPEC_v2.md` が全文版（第1〜7節）へ差し替わったことに伴い、旧版で「仕様が途切れているため未確定」としていた項目を再整理した。  
解決・確定した項目はクローズとして記録し、**今後チーム・実機環境で判断が必要な事項のみ**を未確定課題として残す。

---

## 解決済み（クローズ）項目

| 旧 ID | 項目 | 決定・対応内容 | 根拠・成果物 |
|---|---|---|---|
| OI-01 | C-ABI（`MitakaCore.dll`）の詳細設計 | 仕様第4節どおりの `mitaka_c_api.h`（不透明ハンドル `MtkHandle*`・全15関数 + 検証用 `mtk_get_state_snapshot`・`mtk_last_error`）へ完全置換。旧暫定 `mitaka_core.h` / `mtk_core_*` は未出荷骨格のため二重管理を避けて削除。未接続関数は黙って成功を返さず `MTK_ERR_NOT_CONNECTED` を記録・返却。Phase 3 で `mtk_exec_json_command` を接続済み（残る未接続 API は `mtk_load_warp_mesh` / `MTK_PROJ_DOME_WARPED` のみ）。 | `native/MitakaCore/include/mitaka_c_api.h`, `src/mitaka_c_api.cpp`, `src/mini_json.cpp`, `ADR-001` |
| OI-02 | 描画サーフェス受け渡し方式（`SwapChainPanel` ↔ OpenGL） | 二段構えで確定: Phase 2 ベースライン＆フォールバックは `mtk_render_rgba8`（**Phase 2 ではソフトウェアラスタライザ実装済み**。OpenGL FBO/PBO 接続は次フェーズ）、Phase 3 主系ゼロコピーは `WGL_NV_DX_interop2`（実行時自動フォールバック付き）。 | `ADR-001`, `native/MitakaCore/src/software_renderer.cpp` |
| OI-06（旧 OI-R1 主要部） | `Astro_Commons` の配置構造・取り込み方式・ライセンス確認・実データ検証・ライセンス自動配置 | 正の配置先を `external/Astro_Commons/`、`assets/astro_commons/` を同期成果物置き場と確定。**取り込み方式は `vendored`（コピー同梱）で確定**し、上流コミット `9bab96cb214bc47f6060abdc9382e208492dc894` の必要範囲 25 ファイルを同梱。上流ライセンス（原則 **CC BY 4.0**、`mitaka/constellation_boundaries.json` のみ **CC BY-SA 4.0**）を確認し、`VENDORED.md` / `NOTICE.md` / `cmake/copy_licenses.cmake` に反映。検証スクリプトを実データ形式対応へ拡張し全 6 ファイル検証結果を記録。 | `external/Astro_Commons/VENDORED.md`, `external/Astro_Commons/NOTICE.md`, `external/Astro_Commons/README.md`, `assets/astro_commons/README.md`, `tools/validate-astro-commons.py`, `cmake/copy_licenses.cmake`, `docs/astro-commons-validation.md` |
| OI-10（一部） | 設計成果物（ADR・マッピング・タスク）の配置場所 | `docs/adr/`（ADR-001/002）、`docs/astro-commons-mapping.md`、`docs/implementation-tasks.md` として配置・作成済み。 | `SPEC_v2.md` 第7節 |
| — | WinUI 3 の P/Invoke・スレッドモデル・TFM ガード・ウィンドウ構成 | `[LibraryImport]`、`RenderLoopWorker`（専用単一スレッド + イミュータブルコマンドキュー）、`Directory.Build.props`（既定 `net11.0-windows10.0.26100.0`、上書き可能）、`MainWindow`（5.2構成）+ `DomeOutputWindow` を実装済み。 | `ui/MitakaWinUI/`, `ADR-002` |

---

## 残る判断事項（Open Issues）

### OI-R1: `Astro_Commons` 取り込み方式（vendored で確定・クローズ済み）と運用上の残件

- **確定事項（クローズ）**:
  - 取り込み方式は **`vendored`（リポジトリへコピー同梱）で確定**。
  - 上流 `https://github.com/ehjivh/Astro_Commons` コミット `9bab96cb214bc47f6060abdc9382e208492dc894`（取得日 `2026-12-28`）から星座線関連 25 ファイルを `external/Astro_Commons/` へ取り込み済み（詳細は [`VENDORED.md`](../external/Astro_Commons/VENDORED.md)）。
  - ライセンス確認済み: 原則 **CC BY 4.0**（`LICENSE`）、`mitaka/constellation_boundaries.json` のみ **CC BY-SA 4.0**（`mitaka/ATTRIBUTION.md`）。`NOTICE.md` と `cmake/copy_licenses.cmake` で自動配置に対応済み。
  - 実データ検証済み: `tools/validate-astro-commons.py` を実形式対応へ拡張し、検証結果・既知の原データ異常を [`docs/astro-commons-validation.md`](astro-commons-validation.md) に記録済み。
- **運用上の残件（Phase 2 以降の製品仕様判断）**:
  1. 標準星座線（673 線分）と日本式星座線（`_ja`、772 線分）の既定採用および切替 UI 方針。
  2. **CC BY-SA 4.0** の `mitaka/constellation_boundaries.json` を配布成果物へ同梱するか、除外して既存境界線データを利用するかの最終判断。
  3. 原データ内の重複辺（標準 `Her`・日本式 `Nor`）・自己ループ（日本式 `Aql`/`Aur`/`Vir`）は、Phase 2 正規化ローダ（`astro_commons_loader.cpp`）にて無向重複除外・自己ループスキップと件数記録を実装・単体テスト済み（標準: raw 673 / loaded 672 / dup 1、日本式: raw 772 / loaded 487 / dup 1 / self-loop 3 / unresolved HIP 196 / skipped 281、境界: raw 13,238 / loaded 13,238）。
- **Phase 2 / Phase 3 実装状況の注記**:
  - `mtk_render_rgba8` はソフトウェアラスタライザ（平面透視投影・正距方位図法ドームマスター）で接続済み。OpenGL オフスクリーン FBO（`core_gl_context.cpp`）および既存 `Mitaka/mtk_constellation.cpp` との統合は次フェーズ課題として継続管理。
  - `mtk_step_frame` は JD 進行・フレーム数/累積時間更新まで実装済み。
  - `mtk_exec_json_command` は Phase 3 で実装済み（共通 `mini_json.h/.cpp` 利用、全制御項目＋バッチ・原子的ロールバック・単体テスト済み）。
  - `mtk_load_warp_mesh`（および `MTK_PROJ_DOME_WARPED` 描画）は Phase 4 の範囲として `MTK_ERR_NOT_CONNECTED` と理由文字列を返却する状態を維持。
  - WinUI 側（`MainWindow`, `DomeOutputWindow`, `PresetManager`, `RemoteControlServer`）は `.NET 9` フォールバック互換 API のみで実装済みだが、Windows 実機での `dotnet build`・2 画面／マルチモニタ動作・ホットプラグ・`WGL_NV_DX_interop2` ゼロコピー提示は未検証／次フェーズ課題。
  - 外部制御 `RemoteControlServer` は既定 OFF かつ `127.0.0.1` のみで待ち受ける骨格。LAN 公開時の認証・TLS・アクセス制御方針は実運用前に別途確定が必要。

### OI-R2: ドーム投影の歪み補正・マルチプロジェクション形式（旧 OI-03）

- **現状の既存コード**: `Mitaka/mtk_dome_master.cpp` に 5 面 FBO ドームマスターおよび `load_dome_master_distortion_map()`（OBJ マップ読込）が存在する。
- **未確定事項**:
  1. `mtk_load_warp_mesh()` で既存 OBJ 形式を継続するか、業界標準形式（MPCDI 等）を追加サポートするか。
  2. マルチプロジェクタのエッジブレンディング／輝度・色補正を `MitakaCore.dll` 側で行うか、外部プロジェクタ／メディアサーバに委ねるか。
  3. 1 プロセス複数出力ウィンドウ構成と、既存ネットワーク同期モード（`mtk_network_mode.cpp` / `mtk_tcp.cpp`）の役割分担。
  4. 立体視モード（アナグリフ／SBS／TAB）を `SPEC_v2` で公開するか。

### OI-R3: ARM64（Windows on ARM）正式サポート範囲（旧 OI-04）

- **未確定事項**: ARM64 を正式リリース対象とするか、ベストエフォートとするか。
- **確認済みネイティブ課題**:
  - `Mitaka/mtk_atmosphere.cpp` の SSE1 組み込み関数（`<xmmintrin.h>`）と `common/cpu.cpp` の `__cpuid`（スカラー/NEON 分岐が必要）。
  - DirectInput8 / DirectShow / VFW 等の ARM64 可用性。
  - Windows on ARM 上での OpenGL 実行環境（Compatibility Pack 依存）と `WGL_NV_DX_interop2` 非対応時のフォールバック性能。
  - vcpkg `arm64-windows-static` パッケージ互換性と GitHub Actions ランナー構成。

### OI-R4: 既存 `Mitaka/` 資産の分離手順・CRT 方針・macOS 路線の関係（旧 OI-05）

- **未確定事項**:
  1. `Mitaka/main.cpp`（約 5,985 行、`WinMain`・描画ループ・グローバル状態混在）を `MitakaCore.dll` のオフスクリーン描画から安全に切り離す具体的段階分割。
  2. `MitakaCore.dll` の CRT リンク方針（現状 `/MT`）をそのまま維持するか、`/MD` へ移行するか。
  3. 旧 `SPEC.md` に記載されていた **macOS 対応・SDL3 化・Dear ImGui 化** と、`SPEC_v2.md`（WinUI 3 / .NET 11）の位置づけ（Windows 先行か、コア層のクロスプラットフォーム維持を並行するか）。
  4. 既存 `#include` 大文字・小文字不一致 9 箇所・`gl_framebuffer.h` インクルードガード欠落・`mtk_video_EVR` デストラクタ既存不具合（`docs/phase1-build-notes.md` 参照）の修正タイミング。

### OI-R5: 既存配布データ（星表・テクスチャ・ロケール等）の配置方針（旧 OI-07）

- **未確定事項**:
  1. 実行時のデータディレクトリ解決順序（アプリ同梱 / `%LOCALAPPDATA%` / ユーザー指定 / `mitaka.ini` / CLI 引数）。
  2. データ未配置・一部欠損時の `MitakaCore.dll` と WinUI 3 UI での誘導フロー。
  3. 既存 `SPEC.md` の公開データ自前生成方針と最新カタログ（Gaia DR3 / NASA Exoplanet Archive / MPC / JPL Horizons）の配布・キャッシュ方式。

### OI-R6: .NET 11 / WindowsAppSDK の厳密バージョン固定と配布形態（旧 OI-08）

- **現状**: `ui/MitakaWinUI/Directory.Build.props` で既定 `net11.0-windows10.0.26100.0`（上書き可能）、`MitakaWinUI.csproj` では暫定的に `Microsoft.WindowsAppSDK 1.6.*` / `BuildTools 10.0.26100.*` / `WindowsPackageType=None` を記述（Linux 環境のため `dotnet restore` 未検証）。
- **未確定事項**:
  1. 正式採用する .NET 11 SDK ビルドと互換な `Microsoft.WindowsAppSDK` / `BuildTools` の固定バージョン。
  2. 配布形態（MSIX パッケージ vs Unpackaged Self-contained / Framework-dependent）。
  3. アプリケーションアイコン資産（既存 `Mitaka/icon1.ico` 欠損のため新規作成が必要）。

### OI-R7: ライセンス表示 UI と名称「Mitaka」の取り扱い（旧 OI-09）

- **未確定事項**:
  1. WinUI 3 の「バージョン情報／ライセンス表示」画面へ掲示するサードパーティ表記一覧（Mitaka 1.3.1 MIT、`libjpeg-turbo`、`libpng`、`zlib`、`GLEW`、`FreeType`、`Microsoft.WindowsAppSDK`、`Astro_Commons`［原則 CC BY 4.0 / `mitaka/constellation_boundaries.json` のみ CC BY-SA 4.0、詳細は `external/Astro_Commons/NOTICE.md`］）。
  2. `SPEC.md` 第7章 D-05 で記録された名称「Mitaka」の使用可否および国立天文台 4D2U への通知・確認要否。
  3. ユーザー配置の公式配布データに関する利用条件案内の表示方法。

### OI-R8: Phase 4 CI ワークフロー統合と回帰テスト基盤（旧 OI-10 残件）

- **現状**: `.github/workflows/build-windows.yml` は指示に従い未変更（既存 `Mitaka.exe` ビルド専用）。
- **未確定事項**:
  1. `MitakaCore.dll`・`licenses/`・`MitakaWinUI`・CTest・`validate-astro-commons.py` を既存 `build-windows.yml` に統合するか、別ワークフローに分離するか。
  2. 4K / ドームマスター出力の回帰スクリーンショット比較（GPU 非搭載 CI ランナーでのソフトウェアラスタライザ／比較閾値）の運用設計。
