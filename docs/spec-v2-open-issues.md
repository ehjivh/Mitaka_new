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
| OI-01 | C-ABI（`MitakaCore.dll`）の詳細設計 | 仕様第4節どおりの `mitaka_c_api.h`（不透明ハンドル `MtkHandle*`・全15関数 + 検証用 `mtk_get_state_snapshot`・`mtk_last_error`）へ完全置換。旧暫定 `mitaka_core.h` / `mtk_core_*` は未出荷骨格のため二重管理を避けて削除。未接続関数は黙って成功を返さず `MTK_ERR_NOT_CONNECTED` を記録・返却。 | `native/MitakaCore/include/mitaka_c_api.h`, `src/mitaka_c_api.cpp`, `ADR-001` |
| OI-02 | 描画サーフェス受け渡し方式（`SwapChainPanel` ↔ OpenGL） | 二段構えで確定: Phase 2 ベースライン＆フォールバックは `mtk_render_rgba8`（FBO/PBO 転送）、Phase 3 主系ゼロコピーは `WGL_NV_DX_interop2`（実行時自動フォールバック付き）。 | `ADR-001` |
| OI-06（一部） | `Astro_Commons` の配置構造・検証・ライセンス自動コピー | 正の配置先を `external/Astro_Commons/`、`assets/astro_commons/` を同期成果物置き場と確定。JSON/CSV 検査スクリプトと `licenses/` 自動コピー CMake ルールを実装済み。 | `external/Astro_Commons/README.md`, `assets/astro_commons/README.md`, `tools/validate-astro-commons.py`, `cmake/copy_licenses.cmake` |
| OI-10（一部） | 設計成果物（ADR・マッピング・タスク）の配置場所 | `docs/adr/`（ADR-001/002）、`docs/astro-commons-mapping.md`、`docs/implementation-tasks.md` として配置・作成済み。 | `SPEC_v2.md` 第7節 |
| — | WinUI 3 の P/Invoke・スレッドモデル・TFM ガード・ウィンドウ構成 | `[LibraryImport]`、`RenderLoopWorker`（専用単一スレッド + イミュータブルコマンドキュー）、`Directory.Build.props`（既定 `net11.0-windows10.0.26100.0`、上書き可能）、`MainWindow`（5.2構成）+ `DomeOutputWindow` を実装済み。 | `ui/MitakaWinUI/`, `ADR-002` |

---

## 残る判断事項（Open Issues）

### OI-R1: `Astro_Commons` 実データの取り込み方式と実スキーマ確認（旧 OI-06 残件）

- **未確定事項**:
  1. `external/Astro_Commons/` を `git submodule` で参照するか、特定コミットのスナップショットを vendored 同梱するか。
  2. 上流 `ehjivh/Astro_Commons` の実ライセンス条項（CC BY 4.0 等）およびクレジット表記要件の実ファイル確認。
  3. 実データのファイル形式（JSON / CSV / DAT 等）、座標系（ICRS/J2000 vs HIP ID のみ）、データサイズ・更新頻度。
  4. 文化圏別星座線・多言語ラベルの採用範囲。
- **現状の備え**: 入力仕様（JSON/CSV）を文書化し、`tools/validate-astro-commons.py` と `cmake/copy_licenses.cmake` は実データ投入後すぐ実行できる状態にある。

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
  1. WinUI 3 の「バージョン情報／ライセンス表示」画面へ掲示するサードパーティ表記一覧（Mitaka 1.3.1 MIT、`libjpeg-turbo`、`libpng`、`zlib`、`GLEW`、`FreeType`、`Microsoft.WindowsAppSDK`、`Astro_Commons`）。
  2. `SPEC.md` 第7章 D-05 で記録された名称「Mitaka」の使用可否および国立天文台 4D2U への通知・確認要否。
  3. ユーザー配置の公式配布データに関する利用条件案内の表示方法。

### OI-R8: Phase 4 CI ワークフロー統合と回帰テスト基盤（旧 OI-10 残件）

- **現状**: `.github/workflows/build-windows.yml` は指示に従い未変更（既存 `Mitaka.exe` ビルド専用）。
- **未確定事項**:
  1. `MitakaCore.dll`・`licenses/`・`MitakaWinUI`・CTest・`validate-astro-commons.py` を既存 `build-windows.yml` に統合するか、別ワークフローに分離するか。
  2. 4K / ドームマスター出力の回帰スクリーンショット比較（GPU 非搭載 CI ランナーでのソフトウェアラスタライザ／比較閾値）の運用設計。
