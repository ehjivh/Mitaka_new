# データ出典・クレジット

本リポジトリの定義データ (`data/constellation_lines.json`,
`data/constellation_boundaries.json`) は、以下の一次データから
`tools/build_definitions.py` で変換生成したものである。

## 星座線

- Astro_Commons (米澤 樹) — CC BY 4.0
  https://github.com/ehjivh/Astro_Commons
  `hip/hip_constellation_line.csv` を主入力とし、座標照合に
  `constellation/line/line.csv` を用いた。

## 星座境界線

- E. Delporte, *Délimitation scientifique des constellations*
  (Cambridge University Press, 1930) — IAU が採択した星座境界の原典。
- J2000 座標への変換と補間は P. Barbier による再編データ
  `bound_in_20.txt` を用いた (変換は Explanatory Supplement to the
  Astronomical Almanac の歳差式と SOFA ライブラリによる)。
  https://www.pbarbier.com/constellations/boundaries.html
- ライセンス: Barbier のサイトの Terms of Use (https://www.pbarbier.com/terms.html、
  2020-06-20 更新、2026-12-09 確認) により、同サイトのオリジナルコンテンツは
  CC BY-SA 4.0 である。したがって本境界線データ (`constellation_boundaries.json`)
  は **CC BY-SA 4.0** で再配布する。星座線データ (CC BY 4.0) とはライセンスが
  異なるため、利用時はファイル単位で区別すること。
- 同じ原典に基づく機械可読カタログとして CDS VizieR VI/49
  (Davenhall & Leggett, 1989) がある。

## 形式

- 出力形式は Mitaka (国立天文台) マニュアル 7.6 節の定義 JSON 形式である。
  本データは Mitaka 本体の同梱データを含まない。
