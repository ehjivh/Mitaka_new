# ADR-001: MitakaCore C-ABI 境界と共有サーフェス描画（SwapChainPanel）の選定

- **ステータス**: 採用（Phase 1 設計確定）
- **作成日**: 2026-12-28
- **対象仕様**: [`SPEC_v2.md`](../../SPEC_v2.md) 第1節・第4節・第5節
- **関連文書**: [`ADR-002-render-thread-architecture.md`](ADR-002-render-thread-architecture.md) / [`docs/spec-v2-open-issues.md`](../spec-v2-open-issues.md)

---

## 1. 背景と課題

Mitaka 1.3.1 由来の既存資産（`Mitaka/` および `common/`）は C++ / 固定機能寄り OpenGL（WGL、ディスプレイリスト、`glBegin/glEnd`、GLEW 静的リンク）で実装されている。一方、次期 UI 層は .NET 11 + WinUI 3（DirectX / DXGI 前提の `SwapChainPanel`）であり、以下の 2 つのアーキテクチャ決定が必須となる。

1. ネイティブコア（`MitakaCore.dll`）とマネージド UI（`MitakaWinUI`）の ABI 境界設計
2. OpenGL 描画結果を WinUI 3 `SwapChainPanel`（コンソールプレビュー + セカンダリ全画面ドーム出力）へ提示する方式

---

## 2. 決定事項

### 2.1 純粋な C-ABI 境界（`native/MitakaCore/include/mitaka_c_api.h`）

- 境界は `extern "C"` による純粋な C11 互換 ABI に固定し、C++ 例外・STL 型・Win32 `HWND`/`HDC`/`HGLRC`・CRT ヒープ所有権を一切公開しない。
- インスタンス状態は不透明ハンドル `MtkHandle*` に集約し、全関数は `int32_t` エラーコード（`MTK_OK == 0` / 非 0 エラー）を返す。未接続関数も黙って成功を返さず `MTK_ERR_NOT_CONNECTED` を返し、`mtk_last_error()` に理由を記録する。
- .NET 11 側からの呼び出しは `[LibraryImport("MitakaCore.dll")]` + `[UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]` を使用する（ソースジェネレータ生成で実行時マーシャリングオーバーヘッドとトリミング/AOT 障害を低減）。
- `mtk_last_error()` が返す `const char*` はネイティブ側所有（解放不要）とし、C# 側は `nint` で受けて `Marshal.PtrToStringUTF8()` で複製する（`CoTaskMemFree` によるクラッシュを防止）。
- 第1増分の暫定ヘッダ `mitaka_core.h` / `mtk_core_*` は未出荷骨格のため完全置換し、二重 ABI の乖離を防ぐ。

### 2.2 共有サーフェス描画の二段構え戦略

`SwapChainPanel` への OpenGL 映像提示は、互換性・検証容易性と本番性能を両立する以下の二段構えを採用する。

| 段階 | 方式 | 用途 | 採用理由 |
|---|---|---|---|
| **ベースライン / フォールバック（Phase 2）** | **`mtk_render_rgba8`（オフスクリーン FBO → PBO リードバック → D3D11/Win2D 転送）** | 初期疎通、ドライバ非対応環境、ARM64 初期検証、単体テスト/回帰キャプチャ | GPU ベンダ拡張に依存せず動作が決定論的で、ゴールデンイメージ比較テストへ直結する |
| **主系ゼロコピー（Phase 3 以降）** | **`WGL_NV_DX_interop2`（OpenGL FBO テクスチャ ↔ D3D11/DXGI 共有テクスチャ → `SwapChainPanel`）** | リアルタイム 60fps 運用（PC 平面・2K/4K ドームマスター・デュアル画面送出） | 既存 WGL/OpenGL 資産の改変を抑えつつ CPU コピーを排除し、XAML オーバーレイ合成・DPI スケーリングと両立する |

実行時に `wglDXOpenDeviceNV` / `WGL_NV_DX_interop2` が利用できない場合は、自動的にベースライン（`mtk_render_rgba8` パス）へフォールバックする。

---

## 3. 採用しなかった代替案と理由

- **ANGLE（OpenGL ES → D3D11）を初期主系とする案**:
  - 固定機能 OpenGL（ディスプレイリスト、`glBegin/glEnd`、GLEW 依存）を全量 GL ES 3.0 シェーダーベースへ書き換える必要があり、Phase 2 の立ち上げコストが過大。将来の ARM64 正式化・Core Profile 刷新時の再評価候補として残す。
- **子 `HWND` 埋め込み（HwndHost 相当）**:
  - エアスペース問題により XAML ドロワー・オーバーレイ・半透明 UI との合成ができず、`SPEC_v2.md` 第5.2節の `SwapChainPanel` 要件を満たせない。
- **C++/CLI 中間アセンブリ**:
  - .NET 11 / NativeAOT / ARM64 との互換リスクとビルド複雑性が高く、純粋な C-ABI より保守性が低い。

---

## 4. 制約・リスク・今後の検討事項

1. **CRT 境界**: 現状 `MitakaCore.dll` は既存 `Mitaka.exe` と `x64-windows-static` に合わせて `/MT` を採用している。`MtkHandle*`・文字列・バッファの確保/解放は同一モジュール内に閉じているため `/MT` でも ABI 上安全だが、将来 `/MD` へ移行するかは `docs/spec-v2-open-issues.md` で継続管理する。
2. **デュアルウィンドウのサーフェス所有権**: `MainWindow`（プレビュー）と `DomeOutputWindow`（セカンダリ全画面）の双方で `SwapChainPanel` を持つため、スワップチェーンの生成・リサイズ・`Present` は UI 側またはコア側いずれかへ一元化する必要がある（Phase 3 着手時に詳細インターフェースを拡張）。
3. **ARM64 ドライバ互換**: Windows on ARM では `WGL_NV_DX_interop2` 非対応のケースが想定されるため、フォールバックパスの帯域最適化（PBO ダブルバッファ・縮小プレビュー解像度）が必須となる。
4. **マルチスレッド安全**: OpenGL コンテキストのアフィニティ制約は [`ADR-002`](ADR-002-render-thread-architecture.md) に従う。
