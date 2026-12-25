# Mitaka 再実装 仕様書 v0.1

> **注記（2026-12-25）:** 次期アップデート仕様は [SPEC_v2.md](SPEC_v2.md)（WinUI 3 / .NET 11 / 全天周・PC両対応）を正とし、今後は同仕様書をもとに進める。本書は Phase 1 までの記録として残す。


作成: 2026-12-25 / 状態: D-01 はリポジトリ分割で確定（2026-12-25）。他は末尾参照

## 1. 目的

Mitaka 1.3.1 の公開ソースコード（MIT ライセンス、コピー元:
https://4d2u.nao.ac.jp/mitaka/download/download_old/#list04 ）を土台に、
現行 Mitaka 1.7.4a 相当の機能を自前実装し、プラネタリウム機能を
中心に、Windows・Mac 両対応・現代的なコード形態へ移行する。

機能仕様の正本は Mitaka ナレッジベース（ehjivh/Mitaka-Knowledge-Base、
索引835件・allowlist791件、対象 1.7.4a）とする。1.3.1 ソースに無い
1.7.4a 機能は、ナレッジベースの項目を仕様として新規実装する。

## 2. リポジトリ構成（推奨: 分ける）

| リポジトリ | 役割 |
|---|---|
| ehjivh/Mitaka | 上流 1.3.1 ソースの無改変ミラー。README.md と LICENSE のみ整備済み。以後原則変更しない |
| ehjivh/Mitaka_new | 再実装本体。1.3.1 ソースを初期投入し、改変履歴をここで積む |
| ehjivh/Mitaka-Knowledge-Base | 機能仕様・互換仕様の正本（既存） |
| ehjivh/Mitaka-planetarium | 操作盤（既存）。再実装版の制御対象として接続検証に使う |

分ける理由:
- 出所とライセンス表示が混ざらない（無改変ミラーは検証可能な原典になる）
- 上流が別バージョンを公開した場合に差分を取り込める
- 再実装側は自由に構成変更・履歴整理ができる

分けない場合（ehjivh/Mitaka 内でブランチ運用）は、原典と改変の
境界が履歴でしか追えなくなるため推奨しない。

## 3. 現状の棚卸し（1.3.1 ソース）

- Mitaka/ 217ファイル、common/ 21項目（astro / graphics / interface /
  math / text サブディレクトリ含む）
- main.cpp 約119KB、mtk_menu_bar.cpp 約64KB、mtk_screen_menu.cpp
  約56KB と、単一ファイルへの集中が大きい
- Windows 専用依存: Win32（win_ctrl / win_dlg / win_file、ダイアログ、
  メニューバー）、DirectInput（ジョイスティック）、DirectShow 系
  （動画・メディア）、Winsock（同期投影・TCP）、VFW
- 外部ライブラリ: libjpeg / zlib / libpng / GLEW / FreeType 2.6
- 文字セットはマルチバイト、ランタイムは /MT、VS2015 前提

## 4. 目標アーキテクチャ

### 4.1 言語・ビルド

- C++20、CMake + vcpkg（manifest mode）で依存を固定
- GitHub Actions で Windows / macOS 両ビルドを常時検証
- 警告をエラー化する範囲を段階的に広げる。文字コードは UTF-8 に統一

### 4.2 プラットフォーム層の置換

| 旧 | 新 | 備考 |
|---|---|---|
| Win32 ウィンドウ・入力 | SDL3 | ウィンドウ、入力、ジョイスティック、タイマ |
| DirectInput | SDL3 Gamepad/Joystick | |
| GLEW + 固定機能 OpenGL | OpenGL 3.3 Core + glad | Mac は 4.1 が上限のため 3.3 基準。描画は段階移行 |
| libjpeg/libpng/zlib | stb_image（+必要なら libpng） | 依存削減 |
| FreeType 2.6 | FreeType 現行版（vcpkg） | |
| DirectShow 動画 | 後段（FFmpeg か OS 標準） | Phase 4 以降。初期は無効化 |
| Winsock | SDL3_net か Asio | 同期投影の互換を維持 |
| Win32 ダイアログ・メニュー | Dear ImGui | プラネタリウム操作に寄せた UI。ネイティブメニューは最小限 |

代替案として Qt 6 一本化もあるが、描画ループとドーム投影の自由度、
既存 OpenGL 資産の再利用では SDL3 + ImGui が有利である。

### 4.3 モジュール分割

core（時刻・座標・天体位置計算）/ render（描画）/ data（読み込み）/
ui（ImGui）/ platform（SDL3）/ compat（.mcd・.prg・ini・menu_def の
読み書き）に分け、core は描画・OS 非依存にして単体テスト可能にする。

### 4.4 互換性

- mitaka.ini、.mcd、.prg、menu_def.txt、状態保存ファイルは
  ナレッジベース仕様に沿って互換を維持する
- データファイル（星表・テクスチャ等）は同梱物の再配布条件に触れるため
  リポジトリに含めない。利用者が公式配布物から配置する形とし、
  将来は公開データ（Hipparcos 等）からの自前生成を検討する
- Mitaka-planetarium 操作盤からの制御（.mcd 経由）がそのまま通ることを
  互換性の合格条件の一つとする

## 5. 実装フェーズ

- Phase 0: 原典固定（完了: ehjivh/Mitaka に README/LICENSE 整備）
- Phase 1: Windows で CMake ビルドが通る状態にする。機能変更なし。
  依存を vcpkg 化し、VS2022 で起動確認
- Phase 2: プラットフォーム層置換（SDL3 化、UTF-8 化）。Mac ビルド開始。
  動画・同期投影は一時無効化を許容
- Phase 3: プラネタリウム機能の充足。ナレッジベース索引と 1.3.1 実装の
  差分表を作り、不足機能（1.7.4a 相当）を優先順に実装。
  .mcd/.prg/ini 互換と操作盤接続を検証
- Phase 4: 描画の Core Profile 移行、動画・同期投影の復活、
  ドームマスター・立体視の検証
- Phase 5: 配布形態（Windows: MSIX か zip、Mac: DMG + 公証）、
  利用条件7項への対応確認、公開

各フェーズの合格条件は「ビルド成功」ではなく実機起動と
スモークテスト（ナレッジベースの tests/smoke 4系統）通過とする。

## 6. 検証

- core の単体テスト（Catch2）: 時刻変換、座標変換、天体位置
- ゴールデンイメージ比較: 代表シーンの描画結果を画像で回帰確認
- ナレッジベースの静的チェッカーと検証台帳を互換検証に流用し、
  実機確認済み項目を runtime-verified へ還元する

## 7. ライセンス・公開上の注意

- 1.3.1 ソースは MIT。再実装側も MIT を継続し、著作権表示
  （加藤恒彦・国立天文台 4D2U）を保持する
- 現行 Mitaka の利用条件（非営利限定、副産物公開時の事前書面通知等）は
  バイナリ・同梱データに対するもので、MIT ソースの利用とは別である。
  ただし名称「Mitaka」の使用と、1.7.4a 機能の再現である旨の表示は、
  公開前に国立天文台への確認・通知の要否を判断する（D-05）
- 同梱データは再配布しない

## 8. 判断待ち（D項目）

- D-01 リポジトリを分けるか（推奨: 分ける）。新リポジトリ名
- D-02 UI 基盤: SDL3 + Dear ImGui（推奨）か Qt 6 か
- D-03 描画 API: OpenGL 3.3 Core（推奨）か、将来 Vulkan/Metal 抽象化
  （bgfx 等）を最初から入れるか
- D-04 対象範囲: プラネタリウム優先（推奨）か、宇宙空間モード含め
  全機能か
- D-05 名称と公開方針: 「Mitaka」を名乗るか、別名にするか。
  国立天文台への通知・確認の要否
- D-06 データ方針: 公式配布物の配置前提（推奨）か、公開データからの
  自前生成を初期から含めるか
