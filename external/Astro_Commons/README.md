# external/Astro_Commons（vendored 取り込み済み正配置先）

本ディレクトリは、`SPEC_v2.md` 第1節および第2.1節に基づき、星座線データソース
[`ehjivh/Astro_Commons`](https://github.com/ehjivh/Astro_Commons) を **vendored（コピー同梱）方式で取り込んだ正（canonical）配置先**である。

- **取り込み方式**: `vendored`（確定済み、`git submodule` 不使用）
- **上流コミット**: `9bab96cb214bc47f6060abdc9382e208492dc894`（取得日: `2026-12-28`）
- **取り込み範囲・除外理由・更新手順**: [`VENDORED.md`](VENDORED.md)
- **ライセンス・クレジット表示**: [`LICENSE`](LICENSE)（CC BY 4.0）、[`NOTICE.md`](NOTICE.md)、[`mitaka/ATTRIBUTION.md`](mitaka/ATTRIBUTION.md)（`mitaka/constellation_boundaries.json` のみ CC BY-SA 4.0）
- **実データ検証レポート**: [`docs/astro-commons-validation.md`](../../docs/astro-commons-validation.md)

---

## ディレクトリ役割の整理

| ディレクトリ | 役割 |
|---|---|
| `external/Astro_Commons/`（本ディレクトリ） | 上流 `ehjivh/Astro_Commons` の **vendored 原本（正配置先）** |
| `assets/astro_commons/` | Phase 2 以降で検証・正規化パイプラインを経た**同期成果物（ランタイム同梱物）**の置き場 |
| `licenses/astro_commons/`（ビルド出力） | [`cmake/copy_licenses.cmake`](../../cmake/copy_licenses.cmake) がビルド時に自動収集・配置するライセンス／クレジット文書出力先 |

---

## 同梱構成（概要）

| パス | 内容 |
|---|---|
| `LICENSE` | 上流ルートライセンス原文（CC BY 4.0） |
| `UPSTREAM_README.md` | 上流ルート `README.md` 原文（本ファイルと区別するため改名保存） |
| `VENDORED.md` | vendored 取り込みメタデータ・ファイル一覧・除外理由・更新手順 |
| `NOTICE.md` | 配布向けライセンス表示・クレジット要件文書（`licenses/` 自動配置対象） |
| `constellation/` | 星座線（`line/line.csv`）・名称（`name/name.csv`）・概略位置（`position/position.csv`）および各 README |
| `hip/` | HIP 星座線（標準 / 日本式）・構成恒星（690 星）・恒星名・固有名・明るい 100 星および README |
| `mitaka/` | Mitaka 形式 JSON（標準・日本式星座線 / 境界線）、`ATTRIBUTION.md`、`README.md`、上流検証レポート |

> 静的星図 `svg/`、Stellarium 専用 `stellarium/`（GPLv3 スクリプト含む）、範囲外カタログ `messier/`・`ngc/`、`Astro_Commons.code-workspace` は含めていない（理由は [`VENDORED.md`](VENDORED.md) を参照）。

---

## 検証スクリプト実行例（`tools/validate-astro-commons.py`）

[`tools/validate-astro-commons.py`](../../tools/validate-astro-commons.py) は、合成 SPEC_v2 スキーマ（ヘッダ付き CSV / JSON）および vendored 実データ形式（`mitaka-json`, `astro-line-csv`, `astro-hip-csv`）の両方に対応する。

```bash
# 自己テスト（合成9スイート）
python3 tools/validate-astro-commons.py --self-test

# 標準星座線（赤道座標 CSV）
python3 tools/validate-astro-commons.py external/Astro_Commons/constellation/line/line.csv \
  --names-csv external/Astro_Commons/constellation/name/name.csv

# 標準星座線（HIP ペア CSV）
python3 tools/validate-astro-commons.py external/Astro_Commons/hip/hip_constellation_line.csv \
  --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv

# 標準 / 日本式星座線（Mitaka JSON）
python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_lines.json \
  --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv
python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_lines_ja.json \
  --stars-csv external/Astro_Commons/hip/hip_constellation_line_star.csv

# 星座境界線（Mitaka JSON / EQU(ra, dec)）
python3 tools/validate-astro-commons.py external/Astro_Commons/mitaka/constellation_boundaries.json
```

実データ検証の結果と検出された原データ上の特性（重複辺・自己ループ・日本式 196 HIP 未収録・0h/24h 跨ぎ）は [`docs/astro-commons-validation.md`](../../docs/astro-commons-validation.md) を参照。

関連文書:
- [`VENDORED.md`](VENDORED.md)
- [`NOTICE.md`](NOTICE.md)
- [`docs/astro-commons-validation.md`](../../docs/astro-commons-validation.md)
- [`docs/astro-commons-mapping.md`](../../docs/astro-commons-mapping.md)
- [`assets/astro_commons/README.md`](../../assets/astro_commons/README.md)
- [`docs/spec-v2-open-issues.md`](../../docs/spec-v2-open-issues.md)
