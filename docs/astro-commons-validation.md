# Astro_Commons 実データ検証レポート

- **検証日**: 2026-12-28
- **対象データ配置先**: [`external/Astro_Commons/`](../external/Astro_Commons/VENDORED.md)（vendored 取り込み済み）
- **上流リポジトリ / コミット**: `https://github.com/ehjivh/Astro_Commons` @ `9bab96cb214bc47f6060abdc9382e208492dc894`（`2026-12-09T01:11:15Z`）
- **検証ツール**: [`tools/validate-astro-commons.py`](../tools/validate-astro-commons.py)

---

## 1. 実行コマンド一覧

```bash
# 自己テスト（既存5スイート + 実データ形式4スイート = 計9スイート）
python3 tools/validate-astro-commons.py --self-test

# 1. 標準星座線（赤道座標 CSV）
python3 tools/validate-astro-commons.py external/Astro_Commons/constellation/line/line.csv \
  --names-csv external/Astro_Commons/constellation/name/name.csv

# 2. 標準星座線（HIP ペア CSV）
python3 tools/validate-astro-commons.py external/Astro_Commons/hip/hip_constellation_line.csv \
  --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv

# 3a. 日本式星座線（HIP ペア CSV / 恒星座標表あり）
python3 tools/validate-astro-commons.py external/Astro_Commons/hip/hip_constellation_line_ja.csv \
  --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv

# 3b. 日本式星座線（HIP ペア CSV / トポロジのみ）
python3 tools/validate-astro-commons.py external/Astro_Commons/hip/hip_constellation_line_ja.csv

# 4. 標準星座線（Mitaka JSON）
python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_lines.json \
  --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv

# 5a. 日本式星座線（Mitaka JSON / 恒星座標表あり）
python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_lines_ja.json \
  --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv

# 5b. 日本式星座線（Mitaka JSON / トポロジのみ）
python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_lines_ja.json

# 6. 星座境界線（Mitaka JSON / EQU(ra, dec)）
python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_boundaries.json
```

---

## 2. 検証結果サマリー

自己テスト結果: `validate-astro-commons self-test: ALL 9 synthetic suites PASSED`（終了コード `0`）

| # | 対象ファイル | 判別形式 | 星座数 | ポリライン数 | 線分数 | 0h/24h跨ぎ | エラー | 警告 | 終了コード |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| 1 | `constellation/line/line.csv` | `astro-line-csv` | 89 | 0 | 673 | 8 | 1 | 8 | 1 |
| 2 | `hip/hip_constellation_line.csv` | `astro-hip-csv` | 88 | 0 | 673 | 8 | 1 | 8 | 1 |
| 3a | `hip/hip_constellation_line_ja.csv`（`--stars-csv` あり） | `astro-hip-csv` | 88 | 0 | 772 | 4 | 350 | 4 | 1 |
| 3b | `hip/hip_constellation_line_ja.csv`（`--stars-csv` なし） | `astro-hip-csv` | 88 | 0 | 772 | 0 | 4 | 1 | 1 |
| 4 | `mitaka/constellation_lines.json` | `mitaka-json` | 88 | 159 | 673 | 8 | 1 | 8 | 1 |
| 5a | `mitaka/constellation_lines_ja.json`（`--stars-csv` あり） | `mitaka-json` | 88 | 161 | 772 | 4 | 200 | 4 | 1 |
| 5b | `mitaka/constellation_lines_ja.json`（`--stars-csv` なし） | `mitaka-json` | 88 | 161 | 772 | 0 | 4 | 1 | 1 |
| 6 | `mitaka/constellation_boundaries.json` | `mitaka-json` | 88 | 89 | 13,238 | 20 | 0 | 20 | 0 |

### エラー・警告コード内訳

| # | 対象ファイル | ERROR 内訳 | WARN 内訳 |
|---|---|---|---|
| 1 | `constellation/line/line.csv` | `DUPLICATE_EDGE`: 1 | `RA_SEAM_CROSSING`: 8 |
| 2 | `hip/hip_constellation_line.csv` | `DUPLICATE_EDGE`: 1 | `RA_SEAM_CROSSING`: 8 |
| 3a | `hip/hip_constellation_line_ja.csv`（`--stars-csv` あり） | `UNRESOLVED_HIP`: 346, `DUPLICATE_CONSECUTIVE_VERTEX`: 3, `DUPLICATE_EDGE`: 1 | `RA_SEAM_CROSSING`: 4 |
| 3b | `hip/hip_constellation_line_ja.csv`（`--stars-csv` なし） | `DUPLICATE_CONSECUTIVE_VERTEX`: 3, `DUPLICATE_EDGE`: 1 | `NO_STARS_TABLE`: 1 |
| 4 | `mitaka/constellation_lines.json` | `DUPLICATE_EDGE`: 1 | `RA_SEAM_CROSSING`: 8 |
| 5a | `mitaka/constellation_lines_ja.json`（`--stars-csv` あり） | `UNRESOLVED_HIP`: 196, `DUPLICATE_CONSECUTIVE_VERTEX`: 3, `DUPLICATE_EDGE`: 1 | `RA_SEAM_CROSSING`: 4 |
| 5b | `mitaka/constellation_lines_ja.json`（`--stars-csv` なし） | `DUPLICATE_CONSECUTIVE_VERTEX`: 3, `DUPLICATE_EDGE`: 1 | `NO_STARS_TABLE`: 1 |
| 6 | `mitaka/constellation_boundaries.json` | なし | `RA_SEAM_CROSSING`: 20 |

> **注記**: `hip_constellation_line_ja.csv` では未収録 HIP を線分端点出現ごとにカウントしたため `UNRESOLVED_HIP: 346` となり、`mitaka/constellation_lines_ja.json` では星座/HIP 単位で重複抑止しているためユニーク未収録数に一致する `UNRESOLVED_HIP: 196` となっている。また、`constellation/line/line.csv` の星座数 `89` は、へび座を頭（ID 74 `Ser`）と尾（ID 75 `Ser`）に分割しているためである。

---

## 3. 検出された実データの特性・異常（原データ事実の記録）

本リポジトリでは上流の原データファイル本体を推測修正せず、そのまま同梱している。検出された事象は以下の通り。

### 3.1 標準星座線（3 ファイル共通）

対象: `constellation/line/line.csv`, `hip/hip_constellation_line.csv`, `mitaka/constellation_lines.json`

- **重複辺 1 件**（`DUPLICATE_EDGE`）:
  - `line.csv:row 306`: `40 (Her)` `('RADEC', 269.44125, 29.24778) <-> ('RADEC', 266.61458, 27.72056)`
  - `hip_constellation_line.csv:row 306`: `Her` `HIP 87933 <-> HIP 86974`
  - `mitaka/constellation_lines.json`: `$.ConstellationLines[39].Lines[4][2->3]` `CNST_Her` `HIP 86974 <-> HIP 87933`
- **HIP 解決**: `hip_constellation_line_star.csv`（690 星）で全 690 HIP が未解決 0 件で解決済み。
- **赤経 0h/24h 境界跨ぎ 8 件**（`RA_SEAM_CROSSING`）: `Peg` (2), `Psc` (1), `Scl` (2), `Tuc` (2), `UMi` (1)。いずれも球面 SLERP 補間で連続描画可能。
- **最大球面角距離**: 約 `21.88°`（既定上限 `60.0°` 未満、`ANTIPODAL_SEGMENT` なし）。
- **座標範囲違反**: 0 件。

### 3.2 日本式星座線（`_ja` 2 ファイル共通）

対象: `hip/hip_constellation_line_ja.csv`, `mitaka/constellation_lines_ja.json`

- **自己ループ（ゼロ長線分）3 件**（`DUPLICATE_CONSECUTIVE_VERTEX`）:
  - `Aql`: `HIP 93747 - HIP 93747`（CSV row 4 / JSON `$.ConstellationLines[3].Lines[0][1->2]`）
  - `Aur`: `HIP 23015 - HIP 23015`（CSV row 168 / JSON `$.ConstellationLines[7].Lines[1][2->3]`）
  - `Vir`: `HIP 64238 - HIP 64238`（CSV row 762 / JSON `$.ConstellationLines[85].Lines[1][1->2]`）
- **重複辺 1 件**（`DUPLICATE_EDGE`）:
  - `Nor`: `HIP 79509 <-> HIP 80000`（CSV row 247 / JSON `$.ConstellationLines[56].Lines[0][4->5]`）
- **未収録 HIP 196 個**（`UNRESOLVED_HIP`）:
  - 上流 `hip/hip_constellation_line_star.csv` は標準星座線で使用される 690 星のみを収録しているため、日本式星座線固有の 196 HIP は同 CSV から座標を解決できない。
  - なお、その 196 HIP 自体の実在確認（フル Hipparcos 星表との照合）およびそれらの線分に対する 0h/24h 境界・角距離検査は**未検証**である。
- **解決済み線分での 0h/24h 跨ぎ**: 4 件（最大球面角距離: 約 `25.65°`）。

### 3.3 星座境界線

対象: `mitaka/constellation_boundaries.json`（**CC BY-SA 4.0**）

- **エラー**: 0 件（全 88 星座、89 ポリライン＝へび座 2 分割、13,238 線分、`EQU(ra, dec)` 構文エラー・範囲外・ゼロ長・重複辺すべて 0 件）。
- **赤経 0h/24h 境界跨ぎ 20 件**（`RA_SEAM_CROSSING`）: `And`, `Cas`, `Cep`, `Cet`, `Oct`, `Peg`, `Phe`, `Psc`, `Scl`, `Tuc`, `UMi` 各 1〜2 件。
- **最大球面角距離**: `1.000°`。

### 3.4 上流検証レポートに記載された既知事項

同梱した [`external/Astro_Commons/mitaka/validation_report_constellation_lines.md`](../external/Astro_Commons/mitaka/validation_report_constellation_lines.md) には、以下の原データ側事項が記録されている。

1. `hip/hip_constellation_line_star.csv` の赤緯度数が `0` の行（`-1° < Dec < 0°` を含む可能性）における赤緯符号欠落（同レポートでは「赤緯符号欠陥で説明できる不一致 19 件」と記録）。本リポジトリの調査では `dec_d == 0` の行が 11 件存在することを確認しており、符号 `-` は付与されていない。
2. うみへび座（`Hya`）の 3 線分（`HIP 46776-46509`, `46509-46390`, `46390-48356`）で、`hip_constellation_line_star.csv` と `constellation/line/line.csv` の座標が一致しない（最大偏差 `8.5115°`）。

---

## 4. `tools/validate-astro-commons.py` の拡張内容

既存の合成 JSON / ヘッダ付き CSV スキーマおよび自己テスト 5 スイートを保持したまま、以下を追加した。

- 新規 `--format` 値: `mitaka-json`, `astro-line-csv`, `astro-hip-csv`（`auto` でも自動判別）
- 新規オプション:
  - `--stars-csv`: `hip/hip_constellation_line_star.csv`（14 列ヘッダなし）から HIP 座標表を構築（`dec_d` 先頭の `"-"` で符号判定し `-0` にも対応）
  - `--names-csv`: `constellation/name/name.csv`（4 列ヘッダなし）で星座 ID（1〜89）の妥当性検証と略符表示付与
- `mitaka-json` 検証: `ConstellationLines`（`HIP_<id>`）および `ConstellationBoundaries`（`EQU(ra, dec)`）に対応。`--stars-csv` 未指定時はトポロジ検査のみ実施し `NO_STARS_TABLE` (WARN) を記録
- ヘッダなし CSV 検証: 5 列 `astro-line-csv` および 3 列 `astro-hip-csv` に対応
- 自己テスト拡張: 既存 5 スイートに加え 4 スイート（Suite 6〜9）を追加し、計 9 スイートで全件 PASS を確認

---

## 5. Phase 2 正規化ローダ実装に向けた留意点

1. **重複辺・自己ループの正規化**: 標準版 `Her`（1 件）・日本式版 `Nor`（1 件）の重複辺および日本式版 `Aql`/`Aur`/`Vir`（3 件）の自己ループは、ローダ側で無向エッジ重複除外・ゼロ長線分スキップを行うこと。
2. **座標解決ソース**: Mitaka 本体のフル Hipparcos 星表（`get_star_by_HIP`）から座標を引くことで、`hip_constellation_line_star.csv` の `-1° < Dec < 0°` 符号欠落や日本式版 196 HIP 未収録の問題を回避できる。
3. **赤経 0h/24h 境界跨ぎ**: 標準星座線 8 件・星座境界線 20 件で `|ra2 - ra1| > 180°` が発生するため、[`docs/astro-commons-mapping.md`](astro-commons-mapping.md) 第3節の 3 次元単位球ベクトル＋SLERP 分割を必須とする。
4. **ライセンス区分**: `mitaka/constellation_boundaries.json` のみ **CC BY-SA 4.0** であるため、配布構成に応じて利用可否・クレジット表示をファイル単位で管理すること。
