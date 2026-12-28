# assets/astro_commons（同期成果物置き場）

本ディレクトリは、`ehjivh/Astro_Commons` の**ビルド時同期・正規化済み成果物（ランタイム同梱物）**を配置する場所である。

> **正（canonical）の配置先は [`external/Astro_Commons/`](../../external/Astro_Commons/README.md)（vendored 取り込み済み、コミット `9bab96cb214bc47f6060abdc9382e208492dc894`）である。**  
> 本ディレクトリには上流原本を直接置かず、Phase 2 以降の検証・変換スクリプトを経由した同期成果物および配布用サブセットのみを配置する運用とする。  
> **現段階（Phase 1）では同期成果物は未生成である（原本は `external/Astro_Commons/` に vendored 済み）。**

---

## 位置づけとデータフロー

```text
external/Astro_Commons/  (正: vendored 確定済み上流原本 / 25ファイル)
        │
        ├─▶ tools/validate-astro-commons.py   (欠損・重複・座標範囲・0h/24h境界・HIP解決検査)
        │
        ├─▶ (Phase 2) 正規化・変換コンバータ
        │
        ▼
assets/astro_commons/    (同期成果物: MitakaCore / MitakaWinUI が参照する配布データ)
        │
        └─▶ cmake/copy_licenses.cmake         (LICENSE/NOTICE/ATTRIBUTION を licenses/ へ自動コピー)
```

---

## 関連ファイル・仕様

- vendored 原本配置先: [`external/Astro_Commons/README.md`](../../external/Astro_Commons/README.md)
- 取り込み記録・ライセンス区分・更新手順: [`external/Astro_Commons/VENDORED.md`](../../external/Astro_Commons/VENDORED.md)
- 配布向けクレジット表示文書: [`external/Astro_Commons/NOTICE.md`](../../external/Astro_Commons/NOTICE.md)
- 実データ検証レポート: [`docs/astro-commons-validation.md`](../../docs/astro-commons-validation.md)
- データ検証スクリプト: [`tools/validate-astro-commons.py`](../../tools/validate-astro-commons.py)
- ライセンス自動コピー CMake スクリプト: [`cmake/copy_licenses.cmake`](../../cmake/copy_licenses.cmake)
- `mtk_constellation.cpp` マッピング & 球面 SLERP 設計: [`docs/astro-commons-mapping.md`](../../docs/astro-commons-mapping.md)
- 未確定事項一覧: [`docs/spec-v2-open-issues.md`](../../docs/spec-v2-open-issues.md)
