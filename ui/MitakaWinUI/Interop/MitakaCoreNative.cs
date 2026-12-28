// Mitaka_new — MitakaCore.dll C-ABI LibraryImport 宣言（SPEC_v2 第4節 / 第5.1節）
//
// 対応ヘッダ: native/MitakaCore/include/mitaka_c_api.h
// スレッドモデル: 必ず RenderLoopWorker の専用レンダースレッドから呼び出すこと
// （docs/adr/ADR-002-render-thread-architecture.md を参照）。

using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace MitakaWinUI.Interop;

internal enum MtkErrorCode : int
{
    Ok = 0,
    InvalidHandle = -1,
    InvalidArgument = -2,
    OutOfRange = -3,
    NotConnected = -4,
    IoOrFile = -5,
    Internal = -6,
}

internal enum MtkProjectionMode : int
{
    Perspective = 0,
    DomeFisheye = 1,
    DomeWarped = 2,
}

[StructLayout(LayoutKind.Sequential)]
internal struct MtkDomeConfig
{
    public double FovDeg;
    public double TiltDeg;
    public double CenterX;
    public double CenterY;
    public int OutputWidth;
    public int OutputHeight;
}

[StructLayout(LayoutKind.Sequential)]
internal struct MtkLayerFlags
{
    public byte ConstellationLines;
    public byte ConstellationBounds;
    public byte ConstellationLabels;
    public byte ConstellationArt;
    public byte EqGrid;
    public byte AzGrid;
    public byte EclipticLine;
    public byte Atmosphere;
    public byte MilkyWay;
    public byte Landscape;
}

[StructLayout(LayoutKind.Sequential)]
internal struct MtkStateSnapshot
{
    public MtkProjectionMode ProjectionMode;
    public MtkDomeConfig DomeConfig;
    public MtkLayerFlags LayerFlags;
    public double ObserverLatDeg;
    public double ObserverLonDeg;
    public double ObserverAltM;
    public double JdUtc;
    public float BortleScale;
    public double CameraAzDeg;
    public double CameraAltDeg;
    public double CameraFovDeg;
    public byte PointerVisible;
    public double PointerNormX;
    public double PointerNormY;
    public ulong FrameCount;
    public double AccumulatedDtSec;
}

internal static partial class MitakaCoreNative
{
    internal const string DllName = "MitakaCore.dll";

    // ライフサイクル管理
    [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf8)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial nint mtk_create(string? dataRoot, string? astroCommonsPath);

    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial void mtk_destroy(nint handle);

    // 投影・ドーム設定
    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_set_projection_mode(nint handle, MtkProjectionMode mode);

    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_set_dome_config(nint handle, in MtkDomeConfig config);

    [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf8)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_load_warp_mesh(nint handle, string meshFilePath);

    // 天文・プラネタリウム状態制御
    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_set_layer_flags(nint handle, in MtkLayerFlags flags);

    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_set_observer(nint handle, double latDeg, double lonDeg, double altM);

    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_set_jd(nint handle, double jdUtc);

    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_set_bortle_scale(nint handle, float bortleLevel);

    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_step_frame(nint handle, double dtSec);

    // カメラ・ポインター・コマンド実行
    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_set_camera_look_at(nint handle, double azDeg, double altDeg, double fovDeg);

    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_set_pointer(nint handle, byte visible, double normX, double normY);

    [LibraryImport(DllName, StringMarshalling = StringMarshalling.Utf8)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_exec_json_command(nint handle, string jsonCmd);

    // 描画出力（RGBA8 バッファ）
    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_render_rgba8(nint handle, Span<byte> outRgba, int width, int height);

    // 注: 戻り値はネイティブ側が所有する解放不要の const char* のため nint で受け取る
    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial nint mtk_last_error(nint handle);

    // 状態スナップショット取得（SPEC_v2 第1.1節 / 検証・UI同期用拡張）
    [LibraryImport(DllName)]
    [UnmanagedCallConv(CallConvs = new[] { typeof(CallConvCdecl) })]
    internal static partial int mtk_get_state_snapshot(nint handle, out MtkStateSnapshot outSnapshot);

    internal static string GetLastErrorString(nint handle)
    {
        nint ptr = mtk_last_error(handle);
        return ptr == nint.Zero ? string.Empty : (Marshal.PtrToStringUTF8(ptr) ?? string.Empty);
    }

    internal static string FormatErrorJapanese(int code, string nativeDetail)
    {
        string summary = (MtkErrorCode)code switch
        {
            MtkErrorCode.Ok => "成功",
            MtkErrorCode.InvalidHandle => "ハンドルが無効です",
            MtkErrorCode.InvalidArgument => "引数が無効です",
            MtkErrorCode.OutOfRange => "値が許容範囲外です",
            MtkErrorCode.NotConnected => "未接続（後続フェーズで実装予定）",
            MtkErrorCode.IoOrFile => "ファイル／I/O エラーが発生しました",
            MtkErrorCode.Internal => "内部エラーが発生しました",
            _ => $"不明なエラーコード ({code})",
        };
        return string.IsNullOrWhiteSpace(nativeDetail) ? summary : $"{summary}: {nativeDetail}";
    }
}
