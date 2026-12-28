# Astro_Commons データマッピング設計 & 球面 SLERP 分割パイプライン

- **作成日**: 2026-12-28
- **対象仕様**: [`SPEC_v2.md`](../../SPEC_v2.md) 第2節・第7節
- **関連ソース（実コード調査済み）**:
  - [`Mitaka/mtk_constellation.h`](../../Mitaka/mtk_constellation.h) / [`Mitaka/mtk_constellation.cpp`](../../Mitaka/mtk_constellation.cpp)
  - [`common/astro/constellation.h`](../../common/astro/constellation.h) / [`common/astro/constellation.cpp`](../../common/astro/constellation.cpp)
  - [`Mitaka/mtk_stars.h`](../../Mitaka/mtk_stars.h)
  - [`common/astro/astrometry.h`](../../common/astro/astrometry.h)
  - [`Mitaka/mtk_dome_master.cpp`](../../Mitaka/mtk_dome_master.cpp)
- **検証ツール**: [`tools/validate-astro-commons.py`](../../tools/validate-astro-commons.py)

---

## 1. 現行 `Mitaka/mtk_constellation.cpp` の実データ構造調査

### 1.1 内部構造体とグローバル配列

`Mitaka/mtk_constellation.cpp`（L61–L80）に定義されている現行データ構造は以下の通り。

```cpp
struct constellation
{
    std::string key;                     // "CNST_" + abbr_name（例: "CNST_Ori"）
    char abbr_name[5];                   // IAU 略符（3文字 + NUL）
    char abbr_name2[5];                  // 境界線用略符
    bool bSelected;                      // 選択状態（is_selected(cst.key)）
    float RAdeg, DEdeg;                  // 星座概略位置（赤経・赤緯、度）
    vector3f pos0;                       // 概略位置の単位方向ベクトル（赤道座標）
    vector<vector<long>> lines_HIP;      // 星座線ポリライン配列（HIP番号列）
    vector<RA_DEC> boundary;             // IAU 星座境界線頂点列（赤道座標・度）
};

static vector<constellation> CNST2;      // 88星座データ配列
```

付随する星座絵データ構造:

```cpp
struct constellation_illust
{
    int cnst_ID;                         // get_constellation_ID(abbr_name)
    vector<vector<vector3f>> vLine;      // 赤道→黄道変換済みポリライン（M_R2E * T * pos3）
};
static vector<constellation_illust> vCnstIllust;
```

### 1.2 現行バイナリ読み込み（`constellation_HIP.dat`）と確認された癖・注意点

1. **文字列フィールドのスキップ**: `read_a_constellation()` は略符 2 種を読み込んだ後、英名・英名所有格・日本名（ひらがな）・日本名（漢字）の 4 フィールドをダミー読み込みで破棄し、表示名は `get_string(cst.key)`（ロケール文字列テーブル）から取得する。
2. **概略位置**: `RAdeg`, `DEdeg`（ともに度）から単位球上の `pos0 = (cos(DE)cos(RA), cos(DE)sin(RA), sin(DE))` を生成する。
3. **星座線の既存癖（重要）**: `mtk_constellation.cpp` L142–L152 にて `cst.lines_HIP.resize(num);` の後に `cst.lines_HIP.push_back(vLine);` を行っており、先頭 `num` 個が空ベクタになる既存実装癖がある（描画時は `GL_LINE_STRIP` に 0 頂点を流して実質スキップされているが、新規ローダでは `reserve(num)` のみにして空ベクタを混入させない）。
4. **特殊 HIP ID `HIP == -2`**: `draw_constellation_line_2()`（L420–L423）において、`HIP == -2` は恒星ではなく球状星団 ω 星団（`get_object("GC_NGC_5139")`）の座標を参照する特例処理がある。
5. **境界線の単位変換**: `constellation_HIP.dat` の境界線 RA は **時（hour）単位** で格納されており、読込時に `pos.RAdeg *= 180.0f / 12.0f;` で度単位へ変換している。
6. **座標系（最重要）**:
   - `mtk_star::pos` は **黄道座標系**（`Mitaka/mtk_stars.h` L67 コメント「黄道座標」）で格納されている。
   - `RA_DEC::get_dirc_vec()`（`common/astro/astrometry.h` L91–L99）は **赤道座標系** の方向余弦を返す。
   - 描画空間は黄道座標系のため、赤道座標ベクトル（`cst.pos0`・境界線 `eqPos.get_dirc_vec()`・`Astro_Commons` ICRS/J2000 座標）はすべて変換行列 **`M_R2E`** を掛けて黄道座標へ変換する必要がある。
7. **描画の現状課題**:
   - 星座線（`draw_constellation_line_2`）と境界線（`draw_constellation_boundary`）はいずれも頂点をそのまま `glVertex3fv` で `GL_LINE_STRIP` へ渡しており、**大円補間（球面分割）を行っていない**。
   - そのため、広角透視投影や正距方位図法ドームマスター（`gl_dome_master` の 5 面 FBO 展開・チルト適用時）で長大な線分が直線弦として内側に折れたり歪んだりする。
8. **IAU 略符マッピング**: `common/astro/constellation.h/.cpp` に 88 星座列挙 `CNST_ID` と `ConstellationAbbr[88][4]`（大文字・小文字無視 `stricmp` 検索 `get_constellation_ID()`）が存在する。なお `constellation.cpp` L38 は `#include "Constellation.h"`（実体小文字 `constellation.h`）であり、Phase 2 以降のクロスプラットフォーム化時の整理対象である。

---

## 2. `Astro_Commons` → 内部正規化構造体へのマッピング設計

実データは現時点で未投入のため、Phase 2 で `external/Astro_Commons/` の実スキーマ確定後にパーサ部だけを差し替えられるよう、中間正規化構造体を定義する。

### 2.1 中間正規化構造体（案: `native/MitakaCore/include/astro_commons_loader.h`）

```cpp
struct MtkConstellationVertex {
    int32_t hip_id;       // > 0: HIP カタログ ID、-2: Omega Cen 特例、0: 座標直接指定
    double ra_deg;        // ICRS/J2000.0 赤経 [0.0, 360.0)
    double dec_deg;       // ICRS/J2000.0 赤緯 [-90.0, 90.0]
    double eq_xyz[3];     // 赤道座標単位ベクトル（事前計算）
    double ecl_xyz[3];    // 黄道座標単位ベクトル（M_R2E 適用済み）
};

struct MtkConstellationPolyline {
    std::vector<MtkConstellationVertex> vertices; // 必ず size >= 2
};

struct MtkConstellationRecord {
    std::string abbr;     // IAU 3文字略符（例: "Ori"）
    int32_t cnst_id;      // common/astro/constellation.h の CNST_ID（未知は CNST_NONE）
    std::string key;      // "CNST_" + abbr
    double label_ra_deg;
    double label_dec_deg;
    std::vector<MtkConstellationPolyline> lines;    // Astro_Commons 星座線
    std::vector<MtkConstellationPolyline> bounds;   // 任意: 境界線オーバーレイ
};
```

### 2.2 フィールド対応表

| `Astro_Commons` 側概念 | 検証スキーマキー | 現行 `Mitaka/mtk_constellation.cpp` | 正規化後処理 |
|---|---|---|---|
| 星座略符 / ID | `id` / `constellation` | `abbr_name`, `key = "CNST_" + abbr_name` | `get_constellation_ID()` で `CNST_ID` 解決、キー `"CNST_" + abbr` 生成 |
| 星座線ポリライン / 線分 | `lines[]` / `segments[]` | `lines_HIP` | `vertices.size() >= 2` 保証、空ベクタ排除、重複エッジ除外 |
| 頂点（HIP 参照） | `hip` | `lines_HIP[i][j]`（`-2` は `GC_NGC_5139`） | 3D モードは `get_star_by_HIP(hip).get_pos() - camera_pos` を優先。未登録 HIP の場合は `ra_deg`/`dec_deg` へフォールバック |
| 頂点（ICRS/J2000 座標） | `ra_deg` / `ra_hours`, `dec_deg` | （現行は恒星テーブル依存） | `ra_hours * 15.0` → 度正規化 → 赤道単位ベクトル → `M_R2E` で黄道単位ベクトルへ変換 |
| 星座概略位置 | 任意（未提供時は頂点球面重心） | `RAdeg`, `DEdeg`, `pos0` | 頂点単位ベクトル平均を正規化して算出（0 ベクトル時は先頭頂点） |
| 境界線 | 任意 | `boundary`（読込時 `* 15.0`） | 同一の球面単位ベクトル配列として保持し、SLERP 分割を共有 |

### 2.3 フォールバックと耐障害性（`SPEC_v2.md` 第2.2節）

1. `external/Astro_Commons/` / `assets/astro_commons/` のファイル欠損、JSON/CSV パースエラー、検証 NG が発生した場合:
   - 詳細な理由（パス、行番号、エラーコード）を `MtkHandle::last_error`（`mtk_last_error()`）に記録する。
   - **星座線レイヤーフラグ（`constellation_lines`）のみを安全に無効化**し、他の天体・UI・描画ループの継続動作を保証する。
2. 既存 `constellation_HIP.dat` への自動フォールバックを行うか、無効化にとどめるかは設定オプションで切替可能にする（既定は仕様第2.2節どおり「安全に無効化」）。

---

## 3. 球面 SLERP 分割による星座線描画パイプライン

### 3.1 赤経 0h/24h 境界跨ぎの本質的解消

赤経・赤緯の 2D 空間で直線補間すると、`358.5° → 1.8°`（ペガスス座等）で天球を反対向きに 356.7° 横断する破綻線が発生する。本パイプラインでは **補間前に必ず 3 次元単位球ベクトル $\mathbf{u} \in S^2$ へ変換し、球面上の大円補間（SLERP）を行う** ため、赤経 0h/24h 境界・極点近傍のいずれも幾何学的に完全に連続となる。

### 3.2 適応分割アルゴリズム

各線分の正規化端点ベクトル $\mathbf{u}_0, \mathbf{u}_1$（黄道座標系、$\|\mathbf{u}_0\| = \|\mathbf{u}_1\| = 1$）に対して:

1. **内積と大円角距離の計算**:
   $$c = \mathrm{clamp}(\mathbf{u}_0 \cdot \mathbf{u}_1, -1.0, 1.0), \qquad \omega = \arccos(c)$$
2. **特異点ガード**:
   - $\omega < 10^{-6}\text{ rad}$: ゼロ長線分としてスキップ。
   - $\omega \ge 179.9^\circ$（$\pi - 0.00175\text{ rad}$）: 対蹠点近傍は SLERP 軸が一意に定まらないため描画をスキップし、`mtk_last_error()` / 検証ログへ警告記録（`validate-astro-commons.py` の `ANTIPODAL_SEGMENT` と一致）。
3. **適応分割数**:
   $$N = \max\left(1, \left\lceil \frac{\omega}{\Delta\omega_{\max}} \right\rceil\right)$$
   - 推奨既定値:
     - PC 平面透視投影（`MTK_PROJ_PERSPECTIVE`）: $\Delta\omega_{\max} = 4.0^\circ$（FOV ≥ 100° では `2.0°`）
     - 魚眼ドームマスター / 歪み補正（`MTK_PROJ_DOME_FISHEYE` / `MTK_PROJ_DOME_WARPED`）: $\Delta\omega_{\max} = 2.0^\circ$（正距方位図法の周辺部歪みと 5 面 FBO 境界折れを抑制）
4. **補間点の生成**:
   - 小角領域（$\omega < 0.01\text{ rad}$、約 `0.57°`）: $\sin\omega$ ゼロ除算回避のため **NLERP** を使用:
     $$\mathbf{u}(t) = \mathrm{normalize}\big((1 - t)\mathbf{u}_0 + t\mathbf{u}_1\big), \qquad t = \frac{k}{N}$$
   - 通常角領域: **SLERP** を使用:
     $$\mathbf{u}(t) = \frac{\sin((1-t)\omega)}{\sin\omega}\mathbf{u}_0 + \frac{\sin(t\omega)}{\sin\omega}\mathbf{u}_1, \qquad t = \frac{k}{N}$$
5. **半径投影**:
   - プラネタリウムモード（`MODE_PLANETARIUM`）: $R_{\max} = 1.001$（既存 `mtk_constellation.cpp` と整合）。
   - 3D 宇宙モード（`MODE_3D`）: `get_Rmax()` 球面へ投影（星位置が `Rmax` 未満の近傍星で端点を使用する場合は既存 `flg` 挙動と整合）。

### 3.3 投影・レイヤー統合

```text
[external/Astro_Commons/]
   └─▶ tools/validate-astro-commons.py   (欠損 / 重複 / 座標範囲 / 0h-24h境界 / 対蹠点)
         └─▶ (Phase 2) 正規化ローダ → MtkConstellationRecord[]
               └─▶ 球面 SLERP 適応テッセレータ (CPU 頂点バッファ生成 & キャッシュ / 投影モード別 Δω_max)
                     ├─▶ レイヤー独立制御 (MtkLayerFlags: lines / bounds / labels / art + 透明度)
                     ├─▶ MTK_PROJ_PERSPECTIVE  (PC 平面透視投影)
                     ├─▶ MTK_PROJ_DOME_FISHEYE (mtk_dome_master.cpp 5面 FBO 正距方位図法)
                     └─▶ MTK_PROJ_DOME_WARPED  (Phase 4 ワーピングメッシュ / エッジブレンディング)
```

### 3.4 キャッシュ戦略とメモリ管理

- プラネタリウムモードでは恒星・星座線方向ベクトルがカメラ姿勢に依存しないため、SLERP 分割済み頂点配列（`Δω_max = 2.0°` で 88 星座全体でも通常数千〜1万頂点程度）をロード時に 1 回だけ生成して VBO / 頂点配列へキャッシュする。
- 3D モードではカメラ位置変化による視差が変わるため、カメラ移動量がしきい値を超えた場合のみ端点再計算・再分割を行う（Phase 2 ではまず `GL_LINES` / `GL_LINE_STRIP` の単純パスで正確性を担保し、続けて VBO 化する）。
