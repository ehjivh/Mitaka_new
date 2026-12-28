# ADR-002: OpenGL スレッドアフィニティを保証するレンダースレッド設計

- **ステータス**: 採用（Phase 1 設計確定）
- **作成日**: 2026-12-28
- **対象仕様**: [`SPEC_v2.md`](../../SPEC_v2.md) 第1.1節・第5.1節・第5.2節
- **関連文書**: [`ADR-001-c-abi-and-shared-surface.md`](ADR-001-c-abi-and-shared-surface.md)

---

## 1. 背景と課題

OpenGL（WGL）コンテキストは一度に 1 つの OS スレッドにしかバインドできない（スレッドアフィニティ）。また、既存の `Mitaka/` コアはグローバル変数・ファイルスコープ静的状態（`tyDispMode`, `g_JD`, `swConstellation`, `CNST2`, `dm` 等）を多数保持している。

一方、WinUI 3 の UI スレッドは入力イベント処理・XAML レイアウト・ウィンドウ管理を担うため、UI スレッド上で OpenGL 描画や重たい天文計算を実行するとフレームドロップやデッドロックを招く。

---

## 2. 決定事項

### 2.1 単一専用レンダースレッド（`RenderLoopWorker`）

- `ui/MitakaWinUI/Rendering/RenderLoopWorker.cs` に専用のバックグラウンドスレッド（`Name = "MitakaCore.RenderThread"`）を **1 本** 立てる。
- 以下のすべての `MitakaCore.dll` 呼び出しはこの単一スレッド上からのみ実行する。
  - ライフサイクル: `mtk_create()` / `mtk_destroy()`
  - 状態変更: `mtk_set_projection_mode` / `mtk_set_dome_config` / `mtk_set_layer_flags` / `mtk_set_observer` / `mtk_set_jd` / `mtk_set_bortle_scale` / `mtk_set_camera_look_at` / `mtk_set_pointer` / `mtk_load_warp_mesh` / `mtk_exec_json_command`
  - 進行・描画: `mtk_step_frame` / `mtk_render_rgba8`（および Phase 3 共有サーフェス Present）
  - 状態参照: `mtk_get_state_snapshot` / `mtk_last_error`

### 2.2 イミュータブルな状態コマンドキュー

- UI スレッド → レンダースレッド間は、`ConcurrentQueue<RenderCommand>` と `AutoResetEvent` を用いた非ブロッキング・ロックフリー投入方式を採用する。
- 各コマンドは C# の `sealed record`（イミュータブル）として定義し、UI スレッドからの可変オブジェクト共有を完全に排除する。
  - `SetProjectionModeCommand`, `SetDomeConfigCommand`, `LoadWarpMeshCommand`, `SetLayerFlagsCommand`, `SetObserverCommand`, `SetJdCommand`, `SetBortleScaleCommand`, `SetCameraLookAtCommand`, `SetPointerCommand`, `ExecJsonCommand`, `StepFrameCommand`, `RenderRgba8ProbeCommand`
- **コアレッシング（Phase 2/3 拡張方針）**: マウスドラッグやスライダー連打などで高頻度に発生する `SetCameraLookAtCommand` / `SetPointerCommand` / `SetBortleScaleCommand` / `SetJdCommand` は、1 フレームのキュー消化時に同一種別の最新値のみをコアへ反映することで遅延蓄積を防ぐ。

### 2.3 スナップショット通知（レンダースレッド → UI スレッド）

- レンダースレッドはコマンド適用後およびフレーム終了後に、イミュータブルな `RenderStatusSnapshot`（DLL 可用性、ハンドル生成状態、最新エラーコード、`mtk_last_error` 文字列、FPS、`MtkStateSnapshot?`）を `StatusUpdated` イベントで発火する。
- `MainWindow` は `DispatcherQueue.TryEnqueue(...)` で UI スレッドへマーシャリングして表示を更新する。UI 側がネイティブハンドルを直接読むことはない。

### 2.4 デュアルウィンドウ（2 出力）の同期駆動（Phase 3）

- `MainWindow`（操作コンソールプレビュー）と `DomeOutputWindow`（セカンダリ全画面ドーム出力）の 2 つの出力先は、**同一のレンダースレッド**から 1 回のシミュレーション更新（`mtk_step_frame`）につき同一時刻・同一カメラ/レイヤー状態で順次描画する。
- これにより、プロジェクターごとに別スレッドや別 OpenGL コンテキストを立てる際の時刻ズレ・リソース複製・スレッド間共有コンテキスト障害を回避する。

### 2.5 安全な終了シーケンスと耐障害性

1. `MainWindow.Closed` で先に `DomeOutputWindow` を閉じる（出力サーフェスの参照解除）。
2. `RenderLoopWorker.Dispose()` が `_stopRequested = true` を設定して `_signal.Set()` でレンダースレッドを起床させる。
3. レンダースレッドが `finally` ブロックで `mtk_destroy(handle)` を同一スレッド上で確実に実行する。
4. UI スレッドは最大 2 秒 `Join` してクリーン終了する。
5. `DllNotFoundException` / `EntryPointNotFoundException` / `BadImageFormatException` はレンダースレッド内で捕捉し、日本語の `RenderStatusSnapshot` として UI に通知する（未配置環境でもアプリはクラッシュしない）。

---

## 3. 採用しなかった代替案

- **UI スレッド + `DispatcherTimer`**: OpenGL 描画・カタログ読込・ドームマスター 5 面 FBO 描画で UI 応答性が破綻する。
- **複数レンダースレッド（コンソール用＋ドーム用）**: 既存 `Mitaka/` のグローバル状態と競合し、共有コンテキスト（`wglShareLists`）依存によるドライバ不具合リスクが高い。
- **`lock` による任意スレッドからの直接 P/Invoke**: WGL コンテキストがバインドされていないスレッドから GL 関数を呼ぶと即座にクラッシュ・無描画になるため不採用。

---

## 4. トレードオフと緩和策

- **コマンド反映の 1 フレーム遅延**: 通常の 60Hz では最大 16.6ms 以下で実用上無視できる。将来的に高応答が必要なポインター操作はフレーム先頭でキューを全件ドレインしてから描画する。
- **`MtkHandle` 内部の `std::mutex`**: 単一レンダースレッド運用が原則だが、C-ABI テストや将来の診断用途に備えて C++ 側でも `std::mutex` で最小限の防御を維持する。
