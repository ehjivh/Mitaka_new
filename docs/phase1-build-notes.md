# Phase 1 ビルドメモ（Windows CMake + vcpkg 化）

作成日: 2026-12-25 / 対象: `Mitaka_new`（Mitaka 1.3.1 公開ソース MIT の再実装、Windows / macOS 対応）

---

## 1. ここまでの修正履歴

### 初期投入・基盤整備
- Mitaka 1.3.1 公開ソースを Shift_JIS / CRLF から UTF-8 / LF へ変換し初期投入。`Mitaka/icon1.ico` はバイナリのためリポジトリから除外（`README.md` 参照）。
- `CMakeLists.txt`、`vcpkg.json`（`libjpeg-turbo`, `libpng`, `zlib`, `glew`, `freetype`）、`.github/workflows/build-windows.yml`（`windows-latest` / `x64-windows-static` / Release）を整備。

### GitHub Actions 実行#6 までに入った修正
1. **`common/graphics/bounding_box.h`**: `bbox2` テンプレート内に存在しない `z` メンバー参照があったため削除。
2. **`CMakeLists.txt`**: `UNICODE` 定義を削除（原典 1.3.1 はマルチバイト文字セット前提）。
3. **`CMakeLists.txt`**: `_HAS_STD_BYTE=0` を追加（C++20 の `std::byte` と `using namespace std;` 環境での `byte` 型衝突回避）。
4. **`common/cpu.cpp`**（コミット `bda0f0c`）: MSVC x64 で非対応のインラインアセンブラ（`__asm`）を `<intrin.h>` の `__cpuid` 組み込み関数へ置換。

> 注: 実行#7 の結果は本メモ作成時点で未確認。

### 今回の先回り修正（リンク段階・x64 移行を見据えた確実な修正）
1. **`CMakeLists.txt`**:
   - `if(WIN32)` の `target_link_libraries` で `wsock32` を `ws2_32` へ変更し、`mfuuid` を追加。
   - 根拠:
     - `Mitaka/mtk_video.cpp`（EVR 初期化）が参照する `MR_VIDEO_RENDER_SERVICE`, `IID_IMFGetService`, `IID_IMFVideoDisplayControl` は `mfuuid.lib` に定義されており、`strmiids.lib` のみでは `LNK2001` となる。
     - `common/tcp_udp.h` は `<winsock2.h>`（Winsock 2.0）を使用しており、x64 Windows SDK では `wsock32`（Winsock 1.1）ではなく `ws2_32` をリンクする必要がある。
2. **`Mitaka/Mitaka.rc`**:
   - `#pragma code_page(932)` を `#pragma code_page(65001)` へ変更（UTF-8 BOM なしに変換済みのため）。
   - `IDI_MITAKA_ICON ICON "icon1.ico"` を暫定コメントアウト（`icon1.ico` がリポジトリに存在しないため、`rc.exe` での失敗回避）。
3. **`Mitaka/mtk_atmosphere.cpp`**:
   - `calc_ray_sub_SSE` 内の `__asm { ... }` ブロック（MSVC x64 非対応）を、すでにインクルード済みの `<xmmintrin.h>` の SSE1 組み込み関数（`_mm_sqrt_ps`, `_mm_sub_ps`, `_mm_mul_ps`, `_mm_add_ps`, `_mm_rcp_ps`）へ 1 対 1 で置換。
4. **`Mitaka/mtk_movie.h` / `Mitaka/mtk_movie.cpp` / `Mitaka/main.cpp`**:
   - `mtk_movie::GetEvent` の第 2・第 3 引数と、`OnDirectShowEvent` 内の `prm1`, `prm2` を `long` から `LONG_PTR` へ変更。
   - 根拠: x64 Windows SDK の `IMediaEvent::GetEvent` / `FreeEventParams` は `LONG_PTR*` / `LONG_PTR`（64bit）を要求し、`long*`（32bit）を渡すと `C2664` エラーになる。
5. **`Mitaka/main.cpp`**:
   - `TimeProc` / `KillTimerProc` の第 3〜5 引数を `DWORD` から `DWORD_PTR` へ変更。
   - 根拠: x64 Windows SDK の `LPTIMECALLBACK` は第 3〜5 引数に `DWORD_PTR`（64bit）を要求し、`DWORD`（32bit）のままだと `timeSetEvent` 呼び出しで `C2664` エラーになる。
6. **`Mitaka/mtk_dialog_box.cpp`**:
   - `swprintf(szMax_w, ...)` および `swprintf(szMax_h, ...)` にバッファ要素数 `256` を追加。
   - 根拠: MSVC 2022 UCRT では `_CRT_NON_CONFORMING_SWPRINTFS` 未定義時に ISO C/C++ 準拠の 3 引数以上形式 `swprintf(buf, count, fmt, ...)` が必須であり、2 引数形式は `C2664` エラーになる。

---

## 2. 全ソース静的棚卸し結果（リンク・外部ライブラリ・x64・CRT）

全 146 `.cpp` / 161 `.h`（計 307 ファイル）および `Mitaka/Mitaka.rc` を対象に静的走査を実施した。

### 2.1 DirectShow / DirectInput / VFW / Winsock2 / WinMM の GUID・ライブラリ

| ライブラリ | 主な使用箇所 | 対象 API / GUID 等 |
|---|---|---|
| `strmiids` | `Mitaka/mtk_movie.cpp`, `Mitaka/mtk_video.cpp` | `CLSID_FilterGraph`, `IID_IGraphBuilder`, `IID_IMediaControl`, `IID_IMediaEventEx`, `IID_IMediaSeeking`, `IID_IVideoWindow`, `IID_IBasicVideo`, `CLSID_VideoMixingRenderer`, `IID_IVMRFilterConfig`, `IID_IVMRWindowlessControl`, `CLSID_VideoMixingRenderer9`, `IID_IVMRFilterConfig9`, `IID_IVMRWindowlessControl9`, `CLSID_EnhancedVideoRenderer`, `IID_IBaseFilter` |
| `mfuuid`（今回追加） | `Mitaka/mtk_video.cpp` | `MR_VIDEO_RENDER_SERVICE`, `IID_IMFGetService`, `IID_IMFVideoDisplayControl` |
| `dxguid` / `dinput8` | `common/interface/joystick.cpp` | `DirectInput8Create`, `IID_IDirectInput8`, `c_dfDIJoystick2`, `GUID_Slider`, `GUID_POV` |
| `vfw32` | `common/graphics/avi.cpp` | `AVIFileOpen`, `AVIFileCreateStream`, `AVISaveOptions`, `AVIMakeCompressedStream`, `AVIStreamSetFormat`, `AVIStreamWrite`, `AVIStreamClose`, `AVIFileClose` |
| `ws2_32`（`wsock32` から変更） | `common/tcp_udp.cpp`, `Mitaka/mtk_tcp.cpp` | `WSAStartup`, `WSACleanup`, `socket`, `bind`, `listen`, `accept`, `connect`, `send`, `recv`, `setsockopt`, `closesocket`, `gethostbyaddr`, `gethostbyname`, `inet_addr` |
| `winmm` | `Mitaka/main.cpp`, `common/frame_rate.h` | `timeGetTime`, `timeBeginPeriod`, `timeEndPeriod`, `timeSetEvent`, `timeKillEvent` |
| CMake 既定 Win32 ライブラリ | 複数ファイル | `ole32`（`CoInitialize`, `CoInitializeEx`, `CoUninitialize`, `CoCreateInstance`）, `shell32`（`SHGetFolderPath`）, `comdlg32`（`GetOpenFileName`, `GetSaveFileName`）, `gdi32`, `user32`, `kernel32` |

### 2.2 FreeType
- 使用 API は以下の 7 種のみ: `FT_Init_FreeType`, `FT_Done_FreeType`, `FT_New_Face`, `FT_Done_Face`, `FT_Get_Char_Index`, `FT_Set_Pixel_Sizes`, `FT_Load_Glyph`。
- FreeType 2.6 と現行 vcpkg 版との間に API の破壊的差異は確認されず。

### 2.3 GLEW
- `<gl/glew.h>` をインクルードする全 4 箇所（`Mitaka/main.cpp`, `Mitaka/mtk_3D_model.h`, `common/graphics/gl_framebuffer.h`, `common/graphics/gl_bmp_font.cpp`）のすべてで直前に `#define GLEW_STATIC` が定義されており、`x64-windows-static` と整合している。
- `gl.h` が `glew.h` より先に読み込まれるインクルード順違反は検出されなかった。
- 使用関数は `glewInit`, `glewIsSupported`, `glewIsExtensionSupported`。

### 2.4 libjpeg-turbo / libpng / zlib
- `common/graphics/image.cpp` は libpng 1.6 の不透明アクセサ API（`png_get_IHDR`, `png_get_valid`, `png_get_gAMA`, `png_set_IHDR`, `png_set_gAMA` 等）のみを使用しており、現行 `libpng` と互換。
- `jpeglib.h` は `extern "C" { ... }` で囲われており、同ファイル内で `<windows.h>` も読み込んでいないため `boolean` 等の衝突なし。現行 `libjpeg-turbo` と互換。
- `zlib` は `Z_BEST_COMPRESSION` 定数のみ使用。

### 2.5 未定義シンボル・重複定義チェック
- 全 146 `.cpp` / 161 `.h` を静的走査した結果、呼び出しのある自由関数の未定義、および非 static グローバル変数の複数 `.cpp` 間の重複定義は検出されなかった。
- `Mitaka/mtk_stars.cpp:66` に `extern float ini_obj_z;`（定義側は `Mitaka/mtk_screen.cpp:54` の `static float ini_obj_z;`）があるが、未参照のためリンクに影響しない。

### 2.6 x64 ポインタ→整数変換 / コールバック型
- 修正済み:
  - `IMediaEvent::GetEvent` / `FreeEventParams`（`long` → `LONG_PTR`）
  - `timeSetEvent` コールバック `TimeProc` / `KillTimerProc`（`DWORD` → `DWORD_PTR`）
- 確認済み・問題なし:
  - `GetWindowLong` / `SetWindowLong` は `GWL_STYLE` のみで使用しており、x64 でも問題なし。
  - `DLGPROC` へキャストされている `SaveImageHighResDialogBox`, `About`, `SetTimeDialogBox` は `LRESULT CALLBACK` であり、x64 では `INT_PTR` と同じく 64bit 符号付き整数。
  - `OAHWND`（`LONG_PTR`）への `HWND` キャストは 64bit 幅で問題なし。

### 2.7 旧 CRT 関数の使用状況
静的走査で検出された主な旧 CRT / 非推奨関数（出現箇所数）:
- `stricmp` (59), `fopen` (55), `sprintf` (35), `sscanf` (32), `snprintf` (21), `_wfopen` (8), `wcsicmp` (8), `_splitpath` (7), `strcpy` (6), `_snprintf` (6), `vsprintf` (5), `strncpy` (2), `vsnprintf` (1), `wcscpy` (1), `_makepath` (1), `GetVersionEx` (1)。
- MSVC 既定設定（`/sdl`・`/WX` なし）では C4996 警告のみで通過し、UCRT + 既定の `oldnames.lib` によりリンク可能（`legacy_stdio_definitions.lib` は不要）。
- 2 引数形式の `swprintf`（`Mitaka/mtk_dialog_box.cpp`）のみ C2664 エラーとなるため今回修正済み。

---

## 3. 残るリスク

1. **実ビルド・リンク結果が未確認**:
   - GitHub Actions 実行#7 および今回の先回り修正適用後の MSVC x64 ビルド・リンクは未確認（本作業環境は Linux であり、MSVC / Windows SDK は利用不可）。
2. **`Mitaka/Mitaka.rc` の `#include "afxres.h"`**:
   - `windows-latest` の VS2022 には通常 ATLMFC が含まれるが、MFC 非導入のローカル環境等では `RC1015` になる可能性がある。`MCS_*` / `UDS_*` スタイルも使用しているため、今回は推測で `winres.h` へ置換していない。
3. **`Mitaka/mtk_movie.cpp` の `#include <atlbase.h>`**:
   - `CA2W` 変換のみのために ATL を使用している。ATL 非導入環境ではコンパイルエラーとなる。Phase 2 で DirectShow 撤去時に解消予定。
4. **`Mitaka/mtk_pbuffer.cpp` の `#include <gl/wglext.h>`**:
   - vcpkg の `glew` 経由で `opengl-registry` が推移インストールされない構成になった場合、`vcpkg.json` への `opengl-registry` 明示追加が必要。
5. **実行ファイルアイコン未設定**:
   - `Mitaka/Mitaka.rc` の `icon1.ico` 参照を暫定コメントアウト中。`Mitaka/mtk_window_mode.cpp` と `Mitaka/mtk_network_mode.cpp` の `LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MITAKA_ICON))` は実行時に `NULL` を返す（ビルド・リンクには影響しないが独自アイコンは表示されない）。
6. **ローカル `#include` の大文字・小文字不一致（9 箇所）**:
   - Windows では通過するが、Phase 2 の macOS（大文字・小文字区別 FS）や Linux ではエラーとなる。
     - `Mitaka/main.cpp`: `../common/graphics/gl_Model3d.h`（実体: `gl_Model3D.h`）, `Mitaka.h`（実体: `mitaka.h`）
     - `Mitaka/mtk_globular_clusters.cpp`: `mtk_GC_model.h`（実体: `mtk_gc_model.h`）
     - `Mitaka/mtk_camera_setting.h`: `../common/graphics/3d_common.h`（実体: `3D_common.h`）
     - `Mitaka/mtk_triangle_mesh.h`: `../common/math/triangulation.h`（実体: `Triangulation.h`）
     - `common/astro/constellation.cpp`: `Constellation.h`（実体: `constellation.h`）
     - `common/math/Triangulation.cpp`: `triangulation.h`（実体: `Triangulation.h`）
     - `common/graphics/3ds_loader.h`: `model3D.h`（実体: `Model3D.h`）
     - `common/graphics/obj_loader.h`: `model3D.h`（実体: `Model3D.h`）
7. **`common/graphics/gl_framebuffer.h` にインクルードガードがない**:
   - 複数経路から間接的にインクルードされた場合に再定義エラーの恐れがある（現時点では衝突未確認）。
8. **`#define snprintf _snprintf` マクロ定義**:
   - `Mitaka/main.cpp`, `Mitaka/mtk_font.cpp`, `Mitaka/mtk_on_screen.cpp` の 3 箇所にある。将来のヘッダ追加順によっては標準ヘッダと衝突（`C1189`）するリスクがある。
9. **`common/cpu.h` の `#include <mmintrin.h>`**:
   - x64 MSVC では MMX が非推奨だが、現在は未使用。将来的にコンパイル警告・エラーとなる可能性あり。
10. **Windows 固有 CRT 関数**:
    - `stricmp`, `wcsicmp`, `_splitpath`, `_makepath`, `_wfopen` 等は Phase 2 の macOS 移行時に標準 / POSIX 関数への置換が必須。
11. **大量のコンパイル警告**:
    - C4996 を中心に警告が多数出る見込み（Phase 1 では機能変更なし優先のため未対応）。
12. **原典 1.3.1 由来の既知不具合（Phase 1 では未修正）**:
    - `Mitaka/mtk_video.cpp:469` の `mtk_video_EVR::~mtk_video_EVR()` にある `if (!m_pEVR)` の条件反転によるヌル参照リスク。機能変更禁止のため Phase 1 では修正せず、後段フェーズで対処する。

---

## 4. Phase 2 への移行条件

`SPEC.md` 第 5 章に基づき、以下をすべて満たした時点で Phase 2（SDL3 化・UTF-8 化・macOS ビルド開始）へ移行する。

1. GitHub Actions「Windows ビルド」（VS2022 / x64 / CMake + vcpkg manifest mode）でコンパイル・リソースコンパイル・リンクがすべて成功し、`build/Release/Mitaka.exe` が成果物として保存されること。
2. Windows 実機へ公式配布データ（星表・テクスチャ等）を配置し、`Mitaka.exe` の起動と基本描画（プラネタリウムモード・宇宙空間モード）を確認すること。
3. Mitaka ナレッジベースの `tests/smoke` 4 系統のスモークテストを通過すること。
4. 検証済みの Windows ビルド手順を `README.md` に記載すること。
5. 機能変更なし・原典ライセンス表示維持が確認されていること。
