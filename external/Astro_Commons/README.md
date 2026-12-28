# external/Astro_Commons（上流データ正配置先・プレースホルダ）

本ディレクトリは、`SPEC_v2.md` 第1節および第2.1節に基づき、星座線データソース
[`ehjivh/Astro_Commons`](https://github.com/ehjivh/Astro_Commons) の
**正（canonical）配置先**として位置づけられている。

> **現在の状態（Phase 1 整備段階）**: 実データは未投入であり、`git submodule` も未追加である。
> 正規化・ビルド同期後の成果物配置先は [`assets/astro_commons/`](../../assets/astro_commons/README.md) とする。

---

## ディレクトリ役割の整理

| ディレクトリ | 役割 |
|---|---|
| `external/Astro_Commons/`（本ディレクトリ） | 上流 `ehjivh/Astro_Commons` の**正（ソース原本）**配置先（将来の `git submodule` または vendored 原本） |
| `assets/astro_commons/` | 検証・変換パイプラインを経た**同期成果物（ランタイム同梱物）**の置き場 |
| `licenses/astro_commons/`（ビルド出力） | [`cmake/copy_licenses.cmake`](../../cmake/copy_licenses.cmake) がビルド時に自動収集・配置するライセンス文書出力先 |

---

## 検証スクリプト入力仕様（`tools/validate-astro-commons.py`）

[`tools/validate-astro-commons.py`](../../tools/validate-astro-commons.py) は、実データ投入前でも合成サンプルで自己テストでき、JSON / CSV の両形式を受け付ける。

### 1. JSON 形式（`--format json` または拡張子 `.json`）

トップレベルはオブジェクトとし、`constellations` 配列（または `lines` / `segments` 配列の短縮形）を保持する。任意の `stars` ルックアップ表を指定した場合、各頂点の `hip` 番号が実在するかも検査する。

```json
{
  "coordinate_frame": "ICRS",
  "equinox": "J2000.0",
  "stars": {
    "379": { "ra_deg": 1.23, "dec_deg": 28.91 },
    "677": { "ra_deg": 2.09, "dec_deg": 29.09 }
  },
  "constellations": [
    {
      "id": "And",
      "name": "Andromeda",
      "lines": [
        [
          { "hip": 379, "ra_deg": 1.23, "dec_deg": 28.91 },
          { "hip": 677, "ra_deg": 2.09, "dec_deg": 29.09 }
        ]
      ]
    },
    {
      "id": "Peg",
      "segments": [
        {
          "from": { "ra_hours": 23.95, "dec_deg": 15.2 },
          "to":   { "ra_hours": 0.12,  "dec_deg": 15.4 }
        }
      ]
    }
  ]
}
```

- 頂点は `ra_deg`（`[0.0, 360.0)`）または `ra_hours`（`[0.0, 24.0)`）のいずれかと、`dec_deg`（`[-90.0, 90.0]`）を必須とする。
- `stars` 表が与えられた場合は、`hip` のみ指定した頂点を `stars[str(hip)]` から解決できる。

### 2. CSV 形式（`--format csv` または拡張子 `.csv`）

ヘッダー行付きの 2 種類のスキーマを自動判別する。

1. **ポリライン行形式**:
   ```csv
   constellation,line_id,seq,ra_deg,dec_deg,hip
   And,0,0,1.23,28.91,379
   And,0,1,2.09,29.09,677
   ```
   （`ra_deg` の代わりに `ra_hours` を使用可能。`hip` 列は任意。）

2. **エッジペア行形式**:
   ```csv
   constellation,ra1_deg,dec1_deg,ra2_deg,dec2_deg
   Peg,358.5,15.2,1.8,15.4
   ```
   （`ra1_deg` / `ra2_deg` の代わりに `ra1_hours` / `ra2_hours` を使用可能。）

---

## 検査項目

1. **欠損検査**: 星座 ID・必須列欠落、ポリライン頂点数 < 2、`null`/空/`NaN`/`Inf`、不正 HIP ID（`<= 0` または非整数）、未解決 HIP 参照。
2. **重複検査**: 連続同一頂点（ゼロ長線分）、同一星座内の重複無向エッジ（`(A, B)` と `(B, A)`）、CSV の `(constellation, line_id, seq)` 重複。
3. **座標範囲検査**: `ra_deg` ∈ `[0.0, 360.0)`、`ra_hours` ∈ `[0.0, 24.0)`、`dec_deg` ∈ `[-90.0, 90.0]`、全数値の有限性。
4. **赤経 0h/24h 境界跨ぎ・球面角距離検査**:
   - 端点間で `|ra2 - ra1| > 180.0°` を検出して `ra_seam_crossing` として集計する（既定は SLERP 補間必須の警告、`--strict-seam` 指定時はエラー）。
   - 3 次元単位ベクトル内積 $\theta = \arccos(\mathrm{clamp}(u_1 \cdot u_2, -1, 1))$ により真の球面角距離を計算し、`--max-segment-deg`（既定 `60.0°`）超過または対蹠点近傍（`>= 179.9°`）をエラーとする。

---

## 実行例

```bash
# 合成サンプルでの自己テスト
python3 tools/validate-astro-commons.py --self-test

# 実データ配置後の検証
python3 tools/validate-astro-commons.py external/Astro_Commons/constellations.json
python3 tools/validate-astro-commons.py external/Astro_Commons/constellations.csv --strict-seam
```

関連文書:
- [`docs/astro-commons-mapping.md`](../../docs/astro-commons-mapping.md)
- [`assets/astro_commons/README.md`](../../assets/astro_commons/README.md)
- [`docs/spec-v2-open-issues.md`](../../docs/spec-v2-open-issues.md)
