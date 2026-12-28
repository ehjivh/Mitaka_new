# Mitaka_new 実装タスクリスト（Phase 1 〜 Phase 4）

- **作成日**: 2026-12-28
- **対象仕様**: [`SPEC_v2.md`](../../SPEC_v2.md) 第6節・第7節
- **関連文書**:
  - [`ADR-001-c-abi-and-shared-surface.md`](adr/ADR-001-c-abi-and-shared-surface.md)
  - [`ADR-002-render-thread-architecture.md`](adr/ADR-002-render-thread-architecture.md)
  - [`astro-commons-mapping.md`](astro-commons-mapping.md)
  - [`spec-v2-open-issues.md`](spec-v2-open-issues.md)

---

## Phase 1: 基盤整備・Astro_Commons 検証・設計パッケージ

| 状態 | 種別 | ファイルパス | 内容 |
|---|---|---|---|
| 完了 | 新規 | `native/MitakaCore/include/mitaka_c_api.h` | SPEC_v2 第4節の C-ABI 型・全 15 関数 + `MtkErrorCode` / `MtkStateSnapshot` / `mtk_get_state_snapshot` 定義 |
| 完了 | 新規 | `native/MitakaCore/src/mitaka_c_api.cpp` | ハンドル内状態保持・引数検証・未接続関数の `MTK_ERR_NOT_CONNECTED` + `mtk_last_error` 記録・レガシー同期ガード |
| 完了 | 削除 | `native/MitakaCore/include/mitaka_core.h`, `src/mitaka_core.cpp` | 第1増分暫定 ABI を撤去（仕様 API へ完全置換） |
| 完了 | 新規 | `native/MitakaCore/tests/test_mitaka_c_api.cpp` | ライフサイクル・全8状態グループ・異常系・未接続非0応答の C++ スモークテスト |
| 完了 | 新規 | `cmake/copy_licenses.cmake` | `LICENSE` および `Astro_Commons` 系ライセンス文書の `licenses/` 自動コピーと `MANIFEST.txt` 生成 |
| 完了 | 変更 | `CMakeLists.txt`, `native/MitakaCore/CMakeLists.txt` | `MITAKACORE_EXPORTS`・`MITAKA_CORE_LINK_LEGACY`・`MITAKA_CORE_BUILD_TESTS`・ライセンス自動コピー統合（既存 `Mitaka.exe` ターゲット不変） |
| 完了 | 新規/変更 | `external/Astro_Commons/README.md`, `assets/astro_commons/README.md` | 正配置先／同期成果物置き場の役割整理、検証スクリプト入力 JSON/CSV スキーマ明記 |
| 完了 | 新規 | `tools/validate-astro-commons.py` | 欠損・重複・座標範囲・赤経 0h/24h 境界跨ぎ・球面角距離検査スクリプト（`--self-test` 付き） |
| 完了 | 新規/変更 | `ui/MitakaWinUI/Directory.Build.props`, `MitakaWinUI.csproj`, `Interop/MitakaCoreNative.cs`, `Rendering/RenderLoopWorker.cs`, `DomeOutputWindow.xaml(.cs)`, `MainWindow.xaml(.cs)` | TFM 互換ガード・`[LibraryImport]`・専用レンダースレッド・デュアルウィンドウ・日本語 UI（仕様 5.2 構成） |
| 完了 | 新規/変更 | `docs/adr/ADR-001-*.md`, `docs/adr/ADR-002-*.md`, `docs/astro-commons-mapping.md`, `docs/implementation-tasks.md`, `docs/spec-v2-open-issues.md` | 設計成果物パッケージおよび未確定事項の全文整合 |
| 完了 | 外部依存 | `external/Astro_Commons/` | 上流 `ehjivh/Astro_Commons` 実データ配置（vendored 取り込み済み、25 ファイル）およびライセンス実ファイル確認・検証完了（`docs/astro-commons-validation.md`） |

### Phase 1 ビルド・検証コマンド

```bash
# C11 / C++20 ヘッダ構文検証（Linux）
gcc -std=c11 -Wall -Wextra -Werror -pedantic -fsyntax-only -I native/MitakaCore/include -x c - <<< '#include "mitaka_c_api.h"'
g++ -std=c++20 -Wall -Wextra -Werror -pedantic -fsyntax-only -I native/MitakaCore/include -x c++ - <<< '#include "mitaka_c_api.h"'

# MitakaCore スタンドアロン構成・スモークテスト・ライセンス配置（Linux）
cmake -S native/MitakaCore -B /tmp/mitaka-core-build -DMITAKA_CORE_LINK_LEGACY=OFF -DMITAKA_CORE_BUILD_TESTS=ON
cmake --build /tmp/mitaka-core-build
ctest --test-dir /tmp/mitaka-core-build --output-on-failure

# Astro_Commons 検証スクリプト自己テスト（実データ配置後は対象ファイルパスを指定）
python3 tools/validate-astro-commons.py --self-test
```

### Phase 1 回帰テスト項目
- `test_mitaka_c_api` 全アサーション通過（NULL ハンドル、範囲外、NaN/Inf、未接続 4 関数の非 0 + エラー文字列）
- `validate-astro-commons.py --self-test` の合成 5 スイート全通過
- `licenses/LICENSE-Mitaka.txt` と `MANIFEST.txt` が生成され、模擬 `Astro_Commons/LICENSE` が `licenses/astro_commons/` へコピーされること
- WinUI 配下の全 XML ファイルが整形式であること

---

## Phase 2: MitakaCore.dll 構築・オフスクリーン描画・Astro_Commons 球面 SLERP 星座線レンダラ

| 状態 | 種別 | ファイルパス | 内容 |
|---|---|---|---|
| 完了 | 新規 | `native/MitakaCore/include/astro_commons_loader.h`, `src/astro_commons_loader.cpp` | `docs/astro-commons-mapping.md` の正規化ローダ実装（JSON/HIP CSV 自前パーサ、標準673/日本式772/境界13,238読込、重複辺・自己ループスキップと件数記録、欠損・破損時エラー記録） |
| 完了 | 新規 | `native/MitakaCore/include/slerp_constellation.h`, `src/slerp_constellation.cpp` | 球面 SLERP/NLERP 適応分割テッセレータ（対蹠点ガード・赤経 0h/24h 境界跨ぎ連続保証） |
| 完了 | 新規 | `native/MitakaCore/include/software_renderer.h`, `src/software_renderer.cpp` | ソフトウェア RGBA8 ラスタライザ（`MTK_PROJ_PERSPECTIVE` および `MTK_PROJ_DOME_FISHEYE` の fov/tilt/center オフセット対応、レイヤー独立描画、差し替え可能な `RenderStyle`） |
| 完了（ソフト描画） | 変更 | `native/MitakaCore/src/mitaka_c_api.cpp` | Astro_Commons ロード＆仕様2.2フォールバック、`mtk_step_frame`（JD進行・フレーム数累積）、`mtk_render_rgba8`（ソフトウェア描画・`MTK_PROJ_DOME_WARPED` は Phase 4 未接続）、`mtk_load_warp_mesh`/`mtk_exec_json_command` は Phase 4/3 未接続理由を明記 |
| 完了 | 新規/変更 | `native/MitakaCore/tests/test_astro_commons_and_render.cpp`, `tests/test_mitaka_c_api.cpp` | ローダ実データ件数/異常系・SLERP（端点・距離・0h/24h・NLERP・対蹠点）・投影（平面/魚眼）・`render_rgba8`（非背景/レイヤーOFF）・create/destroy反復の単体テスト拡充（Linux ASan/UBSan 含む全通過） |
| 完了（最小接続） | 変更 | `ui/MitakaWinUI/Rendering/RenderLoopWorker.cs`, `MainWindow.xaml`, `MainWindow.xaml.cs` | `RenderLoopWorker` から `mtk_render_rgba8` の結果を受け取り `WriteableBitmap` / `Image` へ表示する最小接続（Windows ビルド・実行は未検証） |
| 未着手（次フェーズ） | 新規 | `native/MitakaCore/src/core_gl_context.cpp` | `WinMain` 非依存のヘッドレス WGL / オフスクリーン FBO 初期化・破棄（OpenGL 接続） |
| 未着手（次フェーズ） | 変更 | `Mitaka/mtk_constellation.cpp`（最小差分またはフック追加） | Astro_Commons レイヤと既存 `constellation_HIP.dat` レイヤの切替、既存 `Mitaka.exe` 互換維持 |

### Phase 2 ビルド確認コマンド（Windows）

```powershell
vcpkg install --triplet x64-windows-static
cmake -S . -B build -A x64 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows-static -DMITAKA_CORE_BUILD_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

### Phase 2 回帰テスト項目
- 既存 `build/Release/Mitaka.exe` のコンパイル・リンク・基本起動が壊れていないこと
- `build/Release/MitakaCore.dll` が生成され、`licenses/` が同梱されていること
- PC 平面投影（`MTK_PROJ_PERSPECTIVE`）および魚眼ドームマスター投影（`MTK_PROJ_DOME_FISHEYE`）で `mtk_render_rgba8` が非ゼロ画素を含む有効フレームを返すこと
- 赤経 0h/24h を跨ぐ星座線（例: ペガスス座）が大円に沿って連続描画され、反対側への横断線が発生しないこと
- `Astro_Commons` ファイル欠損時にクラッシュせず、`mtk_last_error()` に詳細記録して星座線レイヤーのみ無効化されること
- 反復 `mtk_create` / `mtk_render_rgba8` / `mtk_destroy` でメモリリーク・クラッシュがゼロであること

---

## Phase 3: .NET 11 / WinUI 3 アプリ構築・共有サーフェス・2 画面分離

| 状態 | 種別 | ファイルパス | 内容 |
|---|---|---|---|
| 完了 | 新規 | `native/MitakaCore/include/mini_json.h`, `src/mini_json.cpp` | 既存 `astro_commons_loader.cpp` の最小 JSON パーサ（RFC 8259 サブセット、外部依存なし）を再利用可能な共通モジュールへ抽出 |
| 完了 | 変更 | `native/MitakaCore/src/mitaka_c_api.cpp`, `src/astro_commons_loader.cpp`, `CMakeLists.txt` | `mtk_exec_json_command` 実装（投影モード・全10レイヤー・観測地・JD・ボートル・ドーム設定・カメラ・ポインター・フレーム進行・バッチ）。不正JSON・未知コマンド・型不一致・範囲外値は `MTK_ERR_*` と `mtk_last_error` で返し、ステージング構造体による原子的ロールバックで状態を保護 |
| 完了 | 新規/変更 | `native/MitakaCore/tests/test_json_command.cpp`, `tests/test_mitaka_c_api.cpp` | `mtk_exec_json_command` の正常系・異常系・途中失敗バッチのロールバック検証を追加（Linux CTest / ASan / UBSan 対象） |
| 完了 | 変更 | `ui/MitakaWinUI/Rendering/RenderLoopWorker.cs` | 隣接高頻度コマンドのコアレッシング、`ExecJsonCommand` の結果通知・`Completion` 連携、`SetPlaybackStateCommand` による連続再生対応（全 P/Invoke を専用スレッドへ集約、ADR-002 遵守） |
| 完了 | 新規 | `ui/MitakaWinUI/Services/PresetManager.cs` | 現在状態のプリセット JSON 保存／読込（保存先は `LocalApplicationData\Mitaka_new\presets\`、Unpackaged 対応・更新で消えない領域）、`mtk_exec_json_command` 用バッチ JSON 生成、外部制御設定の永続化 |
| 完了 | 新規 | `ui/MitakaWinUI/Services/RemoteControlServer.cs` | TCP/UDP 外部制御受け口骨格（既定 OFF・ソケット未オープン、有効化時は `127.0.0.1` のみ待受、受信 JSON を `RenderLoopWorker` 経由で `mtk_exec_json_command` へ転送） |
| 完了（Windows ビルド未検証） | 変更 | `ui/MitakaWinUI/MainWindow.xaml`, `MainWindow.xaml.cs` | 仕様 5.2 構成（トップバー: 投影切替・プリセット保存/読込・ドーム出力選択/表示、左ドロワー: 時刻/JD/連続再生・観測地・光害・ドーム設定・全10レイヤー・TCP/UDP 設定、中央: `WriteableBitmap` プレビュー、ボトムドロワー: カメラプリセット・テンプレート・JSON 入力と実行結果表示） |
| 完了（Windows ビルド未検証） | 変更 | `ui/MitakaWinUI/DomeOutputWindow.xaml`, `DomeOutputWindow.xaml.cs` | ボーダーレス全画面、UI オーバーレイなし、Esc で解除・クローズ、メインウィンドウと同一フレームを `WriteableBitmap` で同期表示、`DisplayArea.FindAll()` によるモニタ選択対応 |
| 未着手（次フェーズ） | 新規 | `MitakaNext.sln` | `MitakaWinUI`（x64/ARM64）およびネイティブ連携開発用ソリューション |
| 未着手（次フェーズ） | 新規 | `ui/MitakaWinUI/Rendering/SwapChainPresenter.cs` | `WGL_NV_DX_interop2` 共有テクスチャ（主系ゼロコピー）提示実装 |
| 未着手（次フェーズ） | 変更 | `ui/MitakaWinUI/MitakaWinUI.csproj` | .NET 11 対応の確定済み `Microsoft.WindowsAppSDK` / `BuildTools` バージョン固定、レイヤー透明度 C-ABI 拡張、ドームキャプチャ UI |

### Phase 3 ビルド確認コマンド（Windows）

```powershell
# .NET 11 環境
dotnet build ui/MitakaWinUI/MitakaWinUI.csproj -c Release -p:Platform=x64

# .NET 11 未導入環境でのフォールバック検証
dotnet build ui/MitakaWinUI/MitakaWinUI.csproj -c Release -p:Platform=x64 -p:MitakaTargetFramework=net9.0-windows10.0.26100.0
```

### Phase 3 回帰テスト項目
- UI 操作（投影モード切替・日時送り・観測地変更・ボートル変更・全 10 レイヤー ON/OFF）が描画フレームへ遅延なく反映されること
- ドラッグパン／ホイールズーム／仮想レーザーポインターがコンソールとドーム出力の両方で同期動作すること
- デュアルディスプレイ環境で `DomeOutputWindow` がセカンダリへボーダーレス全画面配置され、UI オーバーレイなしで描画されること
- `MitakaCore.dll` 不在／ABI 不一致時でも例外クラッシュせず日本語エラー通知が表示されること

---

## Phase 4: 最新カタログ・ドーム校正・CI 統合

| 種別 | ファイルパス | 内容 |
|---|---|---|
| 変更 | `Mitaka/mtk_stars.cpp`, `mtk_stars_2.cpp` | Gaia DR3（+ Hipparcos 補完）固有運動・年周視差・色指数ローダ拡張 |
| 変更 | `Mitaka/mtk_nearby_galaxies.cpp`, `mtk_galaxies.cpp` | 近傍銀河・大規模構造（SDSS / 2MASS / Cosmicflows 最新版）対応 |
| 変更 | `Mitaka/mtk_orbital_element.cpp`, `mtk_minor_planets.cpp` | MPC / JPL Horizons 最新軌道要素フォーマット対応 |
| 変更 | `Mitaka/mtk_spacecraft.cpp`, `mtk_spacecraft_model.cpp` | はやぶさ2拡張・OSIRIS-REx・JUICE・Europa Clipper・JWST 軌道/3Dモデル対応 |
| 変更 | `Mitaka/mtk_dome_master.cpp`, `native/MitakaCore/src/mitaka_c_api.cpp` | `mtk_load_warp_mesh` 接続（チルト・オフセット・マルチプロジェクタ歪み補正 & エッジブレンディング） |
| 変更 | `Mitaka/mtk_save_image.cpp`, `mtk_movie.cpp` | 2K / 4K / 8K 正方形ドームマスター連番 PNG/TIFF・動画出力 |
| 変更 | `Mitaka/mtk_font.cpp`, `common/graphics/gl_bmp_font.cpp` | 4K / 8K 高 DPI フォントスケーリング・アンチエイリアス最適化 |
| 変更 | `Mitaka/mtk_atmosphere.cpp`, `mtk_eclipse.cpp`, `mtk_planetary_ring.cpp` | 大気散乱・日食・惑星リング影計算の精度向上 |
| 変更 | `.github/workflows/build-windows.yml`（または新規 `build-winui.yml`） | `MitakaCore.dll` + `licenses/` + `MitakaWinUI` ビルド・CTest・回帰キャプチャ検証の CI 統合（ARM64 マトリクス含む） |
| 新規 | `tests/golden/` | 4K / ドームマスター出力の回帰スクリーンショット比較用リファレンス・比較スクリプト |

### Phase 4 ビルド・検証コマンド

```powershell
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
dotnet build ui/MitakaWinUI/MitakaWinUI.csproj -c Release -p:Platform=x64
# ARM64 対応確定後:
# dotnet build ui/MitakaWinUI/MitakaWinUI.csproj -c Release -p:Platform=ARM64
```

### Phase 4 回帰テスト項目
- 4K（3840x2160 平面）および 4K（4096x4096 ドームマスター）出力のゴールデンイメージ差分テストが許容閾値内で通過すること
- ワーピングメッシュ適用・チルト角変更・中心オフセット変更が正しく反映されること
- Windows CI で `Mitaka.exe`、`MitakaCore.dll`、`licenses/`、`MitakaWinUI` が全通過し成果物が保存されること
