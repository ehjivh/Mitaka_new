# assets/astro_commons（同期成果物置き場・プレースホルダ）

本ディレクトリは、`ehjivh/Astro_Commons` の**ビルド時同期・正規化済み成果物（ランタイム同梱物）**を配置する場所である。

> **正（canonical）の配置先は [`external/Astro_Commons/`](../../external/Astro_Commons/README.md) である。**  
> 本ディレクトリには上流原本を直接置かず、検証・変換スクリプトを経由した同期成果物および配布用サブセットのみを配置する運用とする。  
> **現時点では実データを取り込んでいない（`git submodule` も未追加）。**

---

## 位置づけとデータフロー

```text
external/Astro_Commons/  (正: 上流原本 / submodule または vendored 原本)
        │
        ├─▶ tools/validate-astro-commons.py   (欠損・重複・座標範囲・0h/24h境界検査)
        │
        ├─▶ (Phase 2) 正規化・変換コンバータ
        │
        ▼
assets/astro_commons/    (同期成果物: MitakaCore / MitakaWinUI が参照する配布データ)
        │
        └─▶ cmake/copy_licenses.cmake         (LICENSE/COPYING/NOTICE/ATTRIBUTION を licenses/ へ自動コピー)
```

---

## 関連ファイル・仕様

- 上流原本配置先・入力スキーマ仕様: [`external/Astro_Commons/README.md`](../../external/Astro_Commons/README.md)
- データ検証スクリプト: [`tools/validate-astro-commons.py`](../../tools/validate-astro-commons.py)
- ライセンス自動コピー CMake スクリプト: [`cmake/copy_licenses.cmake`](../../cmake/copy_licenses.cmake)
- `mtk_constellation.cpp` マッピング & 球面 SLERP 設計: [`docs/astro-commons-mapping.md`](../../docs/astro-commons-mapping.md)
- 残る判断事項（submodule vs vendored、実データライセンス確認等）: [`docs/spec-v2-open-issues.md`](../../docs/spec-v2-open-issues.md)
