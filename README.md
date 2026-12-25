# Mitaka_new

Mitaka 1.3.1 の公開ソースコード（MIT ライセンス）を土台に、現行
Mitaka 1.7.4a 相当の機能を自前実装し、プラネタリウム機能を中心に
Windows・Mac 両対応・現代的なコード形態へ移行する再実装プロジェクトである。

- 仕様: [SPEC.md](SPEC.md)
- 原典（無改変ミラー）: https://github.com/ehjivh/Mitaka
- コピー元: https://4d2u.nao.ac.jp/mitaka/download/download_old/#list04
- 機能仕様の正本: https://github.com/ehjivh/Mitaka-Knowledge-Base

## 状態

Phase 1（Windows で CMake ビルドを通す）着手時点。初期投入では
1.3.1 ソースを Shift_JIS / CRLF から UTF-8 / LF へ変換した以外、
コード内容は変更していない。`Mitaka/icon1.ico` はバイナリのため
初期投入に含めていない。

ビルド手順は Phase 1 の検証後にここへ記載する。現時点の
`CMakeLists.txt` は骨格であり、ビルド成功は未検証である。

## ライセンス

MIT License（[LICENSE](LICENSE)）。著作権表示は原典の各ソース
ファイル冒頭の表記（2007-2015 Tsunehiko Kato and 4D2U Project,
National Astronomical Observatory of Japan）に基づく。

同梱データ（星表・テクスチャ等）は含まない。実行には公式配布物の
データ配置が必要である。
