# Mitaka_new

Mitaka 1.3.1 の公開ソースコード（MIT ライセンス）を土台に、現行
Mitaka 1.7.4a 相当の機能を自前実装し、プラネタリウム機能を中心に
Windows・Mac 両対応・現代的なコード形態へ移行する再実装プロジェクトである。

- 仕様: [SPEC_v2.md](SPEC_v2.md)（次期アップデート仕様、正本）／ [SPEC.md](SPEC.md)（Phase 1 までの記録）
- 原典（無改変ミラー）: https://github.com/ehjivh/Mitaka
- コピー元: https://4d2u.nao.ac.jp/mitaka/download/download_old/#list04
- 機能仕様の正本: https://github.com/ehjivh/Mitaka-Knowledge-Base

## 状態

Phase 1（Windows で CMake ビルドを通す）は完了した。GitHub Actions
「Windows ビルド」実行#10（2026-12-25）で、vcpkg による依存
インストール、CMake 構成、ビルド、artifact 保存まで全ステップ成功し、
`Mitaka.exe`（artifact `Mitaka_new-windows`、1.45 MB）が得られている。
修正履歴と残るリスクは `docs/phase1-build-notes.md` に記録した。

実機起動・スモークテストは未実施である。`Mitaka/icon1.ico` は
バイナリのためリポジトリに含まれておらず、リソース参照は
暫定コメントアウト中である。

次は Phase 2（SDL3 化・UTF-8 化、Mac ビルド開始）である。

## Windows ビルド成果物（artifact）の使い方

1. GitHub Actions の artifact（`Mitaka_new-windows`）の zip ファイルを任意のフォルダへ展開する。
2. 展開された `MitakaWinUI` フォルダ内の `MitakaWinUI.exe` を起動する。
3. `MitakaWinUI` フォルダ内には実行に必要なランタイム・依存ファイル・`MitakaCore.dll`・`licenses/`・`external/Astro_Commons/` が同梱されている。`MitakaWinUI.exe` を単独で移動したり、フォルダ内のファイルをばらばらにしたりせず、フォルダ構成を保ったまま使用する。
4. 展開先直下の `Mitaka.exe` はレガシー版である。
5. 未処理例外が発生した場合は `%LOCALAPPDATA%\Mitaka_new\logs\` にログが記録される。

## ライセンス

MIT License（[LICENSE](LICENSE)）。著作権表示は原典の各ソース
ファイル冒頭の表記（2007-2015 Tsunehiko Kato and 4D2U Project,
National Astronomical Observatory of Japan）に基づく。

同梱データ（星表・テクスチャ等）は含まない。実行には公式配布物の
データ配置が必要である。
