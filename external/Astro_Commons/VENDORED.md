# VENDORED.md — Astro_Commons 取り込み記録

本ディレクトリは、[`ehjivh/Astro_Commons`](https://github.com/ehjivh/Astro_Commons) の必要範囲を **vendored（コピー同梱）** 方式で取り込んだ記録である。

---

## 取り込みメタデータ

- **上流リポジトリ URL**: https://github.com/ehjivh/Astro_Commons
- **取得元ベース URL**: `https://raw.githubusercontent.com/ehjivh/Astro_Commons/9bab96cb214bc47f6060abdc9382e208492dc894/`
- **基準コミット**: `9bab96cb214bc47f6060abdc9382e208492dc894`
- **実際に取得したコミット**: `9bab96cb214bc47f6060abdc9382e208492dc894`（コミット日時 `2026-12-09T01:11:15Z`、確認時点で上流 `HEAD`）
- **取得日**: `2026-12-28`
- **取り込み方式**: `vendored`（`git submodule` 不使用、必要ファイルのみコピー同梱）
- **取得規模**: 25 ファイル、783,924 バイト（765.6 KiB）
- **検証結果記録**: [`docs/astro-commons-validation.md`](../../docs/astro-commons-validation.md)

---

## 含めたもの（25 ファイル）

| 配置パス | 上流パス | サイズ (B) | 用途・選択理由 | ライセンス |
|---|---|---:|---|---|
| `LICENSE` | `LICENSE` | 2,256 | 上流ルートライセンス原文（必須同梱） | CC BY 4.0 |
| `UPSTREAM_README.md` | `README.md` | 7,711 | 上流ルート README 原文（Mitaka_new 側 `README.md` と区別するため改名保存） | CC BY 4.0 |
| `constellation/README.md` | `constellation/README.md` | 1,537 | 星座関連 CSV 概要説明 | CC BY 4.0 |
| `constellation/line/README.md` | `constellation/line/README.md` | 390 | `line.csv` カラム定義 | CC BY 4.0 |
| `constellation/line/constellations_list.md` | `constellation/line/constellations_list.md` | 2,812 | 星座一覧・ID 参照表 | CC BY 4.0 |
| `constellation/line/line.csv` | `constellation/line/line.csv` | 27,661 | 赤道座標（J2000.0 度）ベースの標準星座線 673 線分 | CC BY 4.0 |
| `constellation/name/README.md` | `constellation/name/README.md` | 173 | `name.csv` カラム定義 | CC BY 4.0 |
| `constellation/name/name.csv` | `constellation/name/name.csv` | 2,528 | 星座 ID・略符・学名・日本語名対応表（89 行: へび座頭尾分割） | CC BY 4.0 |
| `constellation/position/README.md` | `constellation/position/README.md` | 251 | `position.csv` カラム定義 | CC BY 4.0 |
| `constellation/position/position.csv` | `constellation/position/position.csv` | 1,049 | 星座概略位置（ラベル基準点候補） | CC BY 4.0 |
| `hip/README.md` | `hip/README.md` | 4,343 | HIP 系 CSV カラム定義・参考文献 | CC BY 4.0 |
| `hip/hip_100.csv` | `hip/hip_100.csv` | 9,687 | 明るい恒星 100 星の参照データ（固有名・バイエル符号付き） | CC BY 4.0 |
| `hip/hip_constellation_line.csv` | `hip/hip_constellation_line.csv` | 10,857 | 標準星座線（HIP 番号ペア、673 線分） | CC BY 4.0 |
| `hip/hip_constellation_line_ja.csv` | `hip/hip_constellation_line_ja.csv` | 12,466 | 日本式星座線（HIP 番号ペア、772 線分） | CC BY 4.0 |
| `hip/hip_constellation_line_star.csv` | `hip/hip_constellation_line_star.csv` | 49,813 | 標準星座線構成恒星 690 星の座標・等級・固有運動・色指数 | CC BY 4.0 |
| `hip/hip_name.csv` | `hip/hip_name.csv` | 41,896 | HIP 番号とバイエル符号／フラムスティード番号の対応表 | CC BY 4.0 |
| `hip/hip_proper_name.csv` | `hip/hip_proper_name.csv` | 3,272 | 恒星固有名（英語） | CC BY 4.0 |
| `hip/hip_proper_name_ja.csv` | `hip/hip_proper_name_ja.csv` | 6,807 | 恒星固有名（日本語） | CC BY 4.0 |
| `mitaka/ATTRIBUTION.md` | `mitaka/ATTRIBUTION.md` | 1,692 | 出典および CC BY 4.0 / CC BY-SA 4.0 ライセンス区分文書（必須同梱） | CC BY 4.0（注記文書） |
| `mitaka/README.md` | `mitaka/README.md` | 1,733 | Mitaka 向け JSON 定義群の説明・ライセンス注意事項 | CC BY 4.0 |
| `mitaka/constellation_lines.json` | `mitaka/constellation_lines.json` | 35,538 | Mitaka 形式の標準星座線 JSON（88 星座・673 線分、`HIP_<id>` 参照） | CC BY 4.0 |
| `mitaka/constellation_lines_ja.json` | `mitaka/constellation_lines_ja.json` | 37,916 | Mitaka 形式の日本式星座線 JSON（88 星座・772 線分、`HIP_<id>` 参照） | CC BY 4.0 |
| `mitaka/constellation_boundaries.json` | `mitaka/constellation_boundaries.json` | 519,726 | Mitaka 形式の IAU 星座境界線 JSON（88 星座・13,327 頂点、`EQU(ra, dec)`） | **CC BY-SA 4.0** |
| `mitaka/validation_report_constellation_lines.md` | `mitaka/validation_report_constellation_lines.md` | 1,394 | 上流での標準星座線・境界線検証レポート（既知の原データ不整合記録） | CC BY 4.0 |
| `mitaka/validation_report_constellation_lines_ja.md` | `mitaka/validation_report_constellation_lines_ja.md` | 416 | 上流での日本式星座線・境界線検証レポート | CC BY 4.0 |

### 取り込み範囲の判断理由

- `SPEC_v2.md` 第2節の主目的（星座線・星座境界線・星座名／ラベル・HIP 恒星参照データの整備と検証）に直接必要なファイルに限定した。
- 標準版と日本式版（`_ja`）の双方を保持し、将来の表示切替や検証比較を可能にした。
- ライセンス・出典・カラム定義の根拠を失わないよう、`LICENSE`、`UPSTREAM_README.md`、各ディレクトリの `README.md`、`mitaka/ATTRIBUTION.md`、`mitaka/validation_report_*.md` をすべて含めた。
- 同梱データファイル本体（CSV / JSON）の内容は一切改変していない。

---

## 含めなかったもの（除外対象と理由）

| 上流パス | 除外理由 |
|---|---|
| `svg/`（`svg/hip/`, `svg/tyc/` 合計 1,548 枚の星図 SVG） | Mitaka は OpenGL で動的に星図を描画するため静的 SVG は不要。容量が数百 MB に達しリポジトリ肥大化を招くため除外。 |
| `stellarium/`（`standard/`, `japanese/`, `scripts/*.ssc`） | Stellarium 専用形式であり Mitaka_new の仕様対象外。また `scripts/*.ssc` は GPLv3 ライセンスのため除外。 |
| `messier/` | メシエ天体カタログ。SPEC_v2 第2節の星座線データ整備範囲外のため現段階では除外。 |
| `ngc/` | NGC カタログ。SPEC_v2 第2節の星座線データ整備範囲外のため現段階では除外。 |
| `Astro_Commons.code-workspace` | エディタ設定ファイルでありデータではないため除外。 |

---

## ライセンスと表示要件

1. **原則: Creative Commons Attribution 4.0 International (CC BY 4.0)**
   - 対象: `mitaka/constellation_boundaries.json` を除く全データ・文書ファイル（`LICENSE` 参照）。
   - 条件: 商用利用・複製・再配布・改変可。
   - **必須表示要件**:
     - 元作成者「**Astro commons**」（および保全・派生データ生成元 `ehjivh/Astro_Commons` / 米澤 樹 氏）への適切なクレジット表示
     - ライセンス URL（`https://creativecommons.org/licenses/by/4.0/`）の提供
     - 変更点の明示（抜粋同梱および上流ルート `README.md` → `UPSTREAM_README.md` の改名、データファイル本体は未改変）
2. **例外: `mitaka/constellation_boundaries.json` は CC BY-SA 4.0**
   - 原典: E. Delporte, *Délimitation scientifique des constellations* (Cambridge University Press, 1930)
   - J2000 化再編データ: P. Barbier (`bound_in_20.txt`) — https://www.pbarbier.com/constellations/boundaries.html （Terms of Use: https://www.pbarbier.com/terms.html ）
   - ライセンス URL: `https://creativecommons.org/licenses/by-sa/4.0/`
   - **注意**: 改変・再配布時は同一または互換ライセンス（CC BY-SA 4.0）による継承が必要。CC BY 4.0 の星座線データとはファイル単位で区別すること。CC BY-SA 4.0 を含めない配布構成とする場合は、同ファイルのみ除外する運用が可能。
3. **ビルド時の自動ライセンス配置**
   - `external/Astro_Commons/LICENSE`
   - `external/Astro_Commons/NOTICE.md`（配布向け統合クレジット表示文書）
   - `external/Astro_Commons/mitaka/ATTRIBUTION.md`
   上記 3 ファイルは [`cmake/copy_licenses.cmake`](../../cmake/copy_licenses.cmake) によってビルド成果物の `licenses/astro_commons/` 配下へ自動コピーされ、`licenses/MANIFEST.txt` に記録される。

---

## 更新手順

1. 上流の最新コミットを確認する:
   ```bash
   curl -fsSL "https://api.github.com/repos/ehjivh/Astro_Commons/commits?per_page=5"
   ```
2. 対象コミット SHA を固定し、`https://raw.githubusercontent.com/ehjivh/Astro_Commons/<COMMIT>/<path>` から上記 25 ファイル（`README.md` は `UPSTREAM_README.md` に保存）をリトライ付きで再取得する。
   - **注意**: `raw.githubusercontent.com` は連続アクセスで一時的に HTTP 503 (`Backend.max_conn reached`) を返す場合があるため、待機＋指数バックオフを挟むこと。
   - **注意**: 新規ファイルが追加された場合は、ライセンス（特に GPL や CC BY-SA 等の混入）を必ず確認してから取り込み可否を判断する。
3. 検証スクリプトを実行する:
   ```bash
   python3 tools/validate-astro-commons.py --self-test
   python3 tools/validate-astro-commons.py external/Astro_Commons/constellation/line/line.csv --names-csv external/Astro_Commons/constellation/name/name.csv
   python3 tools/validate-astro-commons.py external/Astro_Commons/hip/hip_constellation_line.csv --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv
   python3 tools/validate-astro-commons.py external/Astro_Commons/hip/hip_constellation_line_ja.csv --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv
   python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_lines.json --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv
   python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_lines_ja.json --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv
   python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_boundaries.json
   ```
4. ライセンス自動配置を確認する:
   ```bash
   cmake -P cmake/copy_licenses.cmake -DSOURCE_ROOT=. -DDEST_DIR=/tmp/mitaka-licenses-check
   ```
5. 本ファイル（`VENDORED.md`）、`NOTICE.md`、`docs/astro-commons-validation.md` のコミット SHA・取得日・ファイルサイズ・検証結果を更新する。
