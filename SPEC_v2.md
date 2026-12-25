# SPEC_v2.md — Mitaka_new 次期アップデート仕様書（WinUI 3 / .NET 11 / 全天周・PC両対応）

- **ベースリポジトリ**: `ehjivh/mitaka_new`（C++ / OpenGL コア資産を継承）
- **星座線データソース**: `https://github.com/ehjivh/Astro_Commons`
- **UI / アプリケーション層**: WinUI 3 + .NET 11（Windows x64 / ARM64 検討）
- **ターゲット表示環境**: 全天周ドーム投影（魚眼ドームマスター／マルチプロジェクション）および PC モニター（平面ビュー）の両対応
- **開発・実装前提**: Meta Muse（アーキテクチャ設計・差分レビュー）＋ Antigravity（コード生成・ビルド・テスト自律実行）

---

## 1. 全体アーキテクチャ（C-ABI 境界分離）

既存の `Mitaka/` および `common/` 配下の天文計算・描画資産を `MitakaCore.dll` として保持し、UI とオーケストレーションを WinUI 3 / .NET 11 に分離する。

```text
[Meta Muse]  ── 設計書・ADR・スキーマ確定 ──┐
                                              ▼
[Antigravity] ── 自律実装・ビルド・回帰試験 ── [Repo: ehjivh/mitaka_new]
                                                ├── native/MitakaCore/   (C++20 / OpenGL / C-ABI)
                                                ├── assets/astro_commons/ (git submodule / vendored)
                                                └── ui/MitakaWinUI/      (WinUI 3 / .NET 11 / SwapChainPanel)