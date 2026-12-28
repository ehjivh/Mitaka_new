# Astro_Commons — Third-Party Notice and Attribution

本ソフトウェア（Mitaka_new）は、`ehjivh/Astro_Commons` から取得した星座線・星座境界線・関連カタログデータの一部を同梱しています。配布・利用の際は、以下の原典クレジットおよびライセンス条件に従ってください。

- **上流リポジトリ**: https://github.com/ehjivh/Astro_Commons
- **取得コミット**: `9bab96cb214bc47f6060abdc9382e208492dc894`
- **取得日**: 2026-12-28

---

## 1. 星座線・星座名・位置・HIP 関連データ（CC BY 4.0）

- **対象**: `LICENSE`、`UPSTREAM_README.md`、`constellation/`、`hip/`、`mitaka/constellation_lines.json`、`mitaka/constellation_lines_ja.json`、`mitaka/README.md`、`mitaka/validation_report_*.md`
- **ライセンス**: Creative Commons Attribution 4.0 International (CC BY 4.0)
  - ライセンス全文/詳細: https://creativecommons.org/licenses/by/4.0/ （日本語: https://creativecommons.org/licenses/by/4.0/deed.ja ）
- **クレジット（原典表示）**:
  - 元の作成者: **Astro commons**
  - 保全・派生データ作成: `ehjivh/Astro_Commons`（米澤 樹 氏） — https://github.com/ehjivh/Astro_Commons
  - 元サイト（現在閉鎖）: `http://astro.starfree.jp/commons/`
- **変更の有無（Mitaka_new での変更点）**:
  - 上流リポジトリから星座線データとして必要なサブセットのみを抜粋して同梱（vendored）しています。
  - 上流ルート `README.md` は、Mitaka_new 側案内文書と区別するため `UPSTREAM_README.md` に改名して原典のまま保存しています。
  - 同梱したデータファイル本体（CSV / JSON）の内容は改変していません。
- **同梱ライセンス原文**: `licenses/astro_commons/LICENSE`

---

## 2. 星座境界線データ `mitaka/constellation_boundaries.json`（CC BY-SA 4.0）

**注意**: `mitaka/constellation_boundaries.json` は上記 CC BY 4.0 データとはライセンスが異なります（ファイル単位で区別してください）。

- **対象**: `mitaka/constellation_boundaries.json`
- **ライセンス**: Creative Commons Attribution-ShareAlike 4.0 International (CC BY-SA 4.0)
  - ライセンス詳細: https://creativecommons.org/licenses/by-sa/4.0/
  - 継承（ShareAlike）条件: 本データを改変・翻案・再配布する場合は、同一または互換のライセンス（CC BY-SA 4.0）の下で公開する必要があります。
- **クレジット（原典表示）**:
  - 原典: E. Delporte, *Délimitation scientifique des constellations* (Cambridge University Press, 1930)
  - J2000 変換・補間再編: P. Barbier (`bound_in_20.txt`) — https://www.pbarbier.com/constellations/boundaries.html
  - Terms of Use: https://www.pbarbier.com/terms.html
- **変更の有無**: データファイル本体は未改変です。
- **詳細出典文書**: `licenses/astro_commons/mitaka/ATTRIBUTION.md`

---

## 3. 原データ上の注意

`hip/` 基礎データの参照カタログ（Hipparcos Main Catalog: Perryman et al., 1997）等の学術文献・出典については、`external/Astro_Commons/hip/README.md` および `external/Astro_Commons/mitaka/ATTRIBUTION.md` を参照してください。
