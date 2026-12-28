# Astro Commons

## プロジェクトの目的

本プロジェクトは、すでに閉鎖された天文学関連のウェブサイト「Astro commons」のデータをサルベージし、改めて活用できるようにすることを目的としています。
元のサイトで公開されていた星座やメシエ天体などの貴重なデータ（SVG画像等）を保全し、今後も再利用可能な形で残すことを目指しています。

## 関連URL

* **元のURL (現在閉鎖):**
  http://astro.starfree.jp/commons/

* **ウェブアーカイブ (Wayback Machine):**
  * [Astro commons (2022年3月29日時点)](https://web.archive.org/web/20220329101207/http://astronomy.webcrow.jp/)
  * [Astro commons (2023年12月4日時点)](https://web.archive.org/web/20231204062417/http://astro.starfree.jp/commons/#time)

## ディレクトリ構成とデータ概要

* `constellation/` : 星座に関するデータ群
  * `line/` : 星座を結ぶ線のデータ (`line.csv` など)
  * `name/` : 星座の名称データ (`name.csv` など)
  * `position/` : 星座のおおよその位置・座標データ (`position.csv` など)
* `messier/` : メシエ天体に関するデータ群
  * `messier.csv` などの天体カタログデータ
* `svg/` : SVG形式の星図画像データ群 (全天を774エリアに分割)
  * `hip/` : ヒッパルコス星表 (約11.8万個の恒星) に基づく星図
  * `tyc/` : ティコ第2星表＋ヒッパルコス星表 (約243万個の恒星) に基づく星図
* `mitaka/` : Mitaka (国立天文台) で読み込める星座線JSON (標準・日本式)。本リポジトリのHIP星座線データから生成
* `stellarium/` : Stellarium用スカイカルチャ (標準・日本式の星座線) とスクリプト群。スクリプト (`scripts/`) のみGPLv3

## ライセンス

本プロジェクトで提供されているデータは、原則として **クリエイティブ・コモンズ 表示 4.0 国際 (CC BY 4.0)** ライセンスの下で提供されます。

**ライセンス詳細:**
https://creativecommons.org/licenses/by/4.0/deed.ja

**主な条件:**
*   **表示 (Attribution):** 元のデータソース（Astro commons）を適切にクレジットして表示する必要があります。
*   **複製・再配布:** 許可されています。
*   **改変・二次利用:** 許可されています。
*   **営利目的:** 許可されています。

ご利用の際は、元サイト名（Astro commons）への言及をクレジットとして明記してください。

## AI向けの補足情報 (Notes for AI Agents)

本リポジトリを自動で解析・利用するAIアシスタントやエージェント向けのコンテキスト情報です。

* **データ構造とスキーマ定義:** 
  各データディレクトリ（`hip/`、`ngc/`、`messier/`、`constellation/` など）には、対応するCSVデータの構造やカラム定義を説明したMarkdownファイル（例: `hip.md`、`ngc.md`、`messier_catalog_data.md` など）が配置されています。
  CSVファイルにはヘッダー行が含まれていないものが多いため、データのパースや加工を行う際は、**必ず各ディレクトリ内の該当Markdownファイルを参照してカラムの意味を特定**してください。
* **文字エンコーディング:** 
  テキストファイルおよびCSVファイルは原則として `UTF-8` でエンコードされています。
* **主要なカタログとフォルダ:**
  * `hip/`: ヒッパルコス星表 (Hipparcos Catalogue)。恒星の位置、視等級、固有名、星座線の構成データなどを含みます。
  * `ngc/`: ニュージェネラルカタログ (New General Catalogue)。
  * `messier/`: メシエカタログ (Messier Catalogue)。
  * `constellation/`: 星座の略符、名称、領域、星座線などのメタデータ。
  * `svg/`: 上記データ等を元に描画された星図のSVG画像群。
* **ドキュメント言語:** 
  本リポジトリ内のドキュメントやデータ中の名称の多くは日本語 (Japanese) で記述されています。適宜翻訳して処理してください。

  ---

## English Overview

### Project Purpose

This project aims to salvage and preserve data from the now-closed astronomy website **Astro commons** so that it can be reused in the future. It restores valuable datasets—such as constellations, Messier objects, and SVG star charts—originally published on the site and keeps them in a reusable form.

### Related URLs

- **Original URL (closed):**
  http://astro.starfree.jp/commons/

- **Web Archive (Wayback Machine):**
  - [Astro commons (March 29, 2022)](https://web.archive.org/web/20220329101207/http://astronomy.webcrow.jp/)
  - [Astro commons (December 4, 2023)](https://web.archive.org/web/20231204062417/http://astro.starfree.jp/commons/#time)

### Directory Structure and Data Overview

- `constellation/` : Constellation datasets
  - `line/` : Constellation line data (`line.csv`, etc.)
  - `name/` : Constellation name data (`name.csv`, etc.)
  - `position/` : Approximate constellation position/coordinate data (`position.csv`, etc.)
- `messier/` : Messier object datasets
  - Catalog data such as `messier.csv`
- `svg/` : SVG star chart images (dividing the entire sky into 774 areas)
  - `hip/` : Star charts based on the Hipparcos Catalogue (~118,000 stars)
  - `tyc/` : Star charts based on the Tycho-2 Catalogue and Hipparcos Catalogue (~2.43 million stars)
- `mitaka/` : Constellation line JSON files (standard and Japanese variants) readable by Mitaka (NAOJ), generated from the HIP constellation line data in this repository
- `stellarium/` : Stellarium sky cultures (standard and Japanese constellation lines) and scripts. The scripts (`scripts/`) are licensed under GPLv3

### License

Unless otherwise noted, data provided in this project is licensed under **Creative Commons Attribution 4.0 International (CC BY 4.0)**.

**License Details:**
https://creativecommons.org/licenses/by/4.0/deed.en

**Key Terms:**
- **Attribution:** You must give appropriate credit to the original data source (**Astro commons**).
- **Share:** Copying and redistributing the material is permitted.
- **Adapt:** Remixing, transforming, and building upon the material is permitted.
- **Commercial Use:** Permitted.

When using these datasets, please include credit referencing the original site name (**Astro commons**).

### Notes for AI Agents

Context information for AI assistants and agents automatically parsing or using this repository:

- **Data Structure and Schema Definitions:**
  Data directories (such as `hip/`, `ngc/`, `messier/`, and `constellation/`) contain Markdown files describing CSV structures and column definitions (e.g., `hip.md`, `ngc.md`, `messier_catalog_data.md`). Many CSV files do not have header rows; **always refer to the corresponding Markdown file in each directory** to identify column meanings when parsing or processing data.
- **Character Encoding:**
  Text and CSV files are encoded in `UTF-8` by default.
- **Major Catalogs and Folders:**
  - `hip/`: Hipparcos Catalogue. Includes star positions, visual magnitudes, proper names, and constellation line definitions.
  - `ngc/`: New General Catalogue.
  - `messier/`: Messier Catalogue.
  - `constellation/`: Metadata including constellation abbreviations, names, regions, and constellation lines.
  - `svg/`: SVG star chart images rendered from the underlying data.
- **Document Language:**
  Much of the documentation and many object/item names in this repository are written in Japanese. Translate and process them as needed.
