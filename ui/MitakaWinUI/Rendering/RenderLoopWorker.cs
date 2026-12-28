// Mitaka_new — 専用レンダースレッド & イミュータブル状態コマンドキュー
//
// SPEC_v2 第5.1節 / docs/adr/ADR-002-render-thread-architecture.md:
// OpenGL コンテキストのスレッドアフィニティを厳守するため、MitakaCore の全呼び出しを
// 専用の単一スレッド (MitakaCore.RenderThread) へ集約する。

using System;
using System.Collections.Concurrent;
using System.Diagnostics;
using System.Threading;
using MitakaWinUI.Interop;

namespace MitakaWinUI.Rendering;

internal abstract record RenderCommand;

internal sealed record SetProjectionModeCommand(MtkProjectionMode Mode) : RenderCommand;
internal sealed record SetDomeConfigCommand(MtkDomeConfig Config) : RenderCommand;
internal sealed record LoadWarpMeshCommand(string MeshFilePath) : RenderCommand;
internal sealed record SetLayerFlagsCommand(MtkLayerFlags Flags) : RenderCommand;
internal sealed record SetObserverCommand(double LatDeg, double LonDeg, double AltM) : RenderCommand;
internal sealed record SetJdCommand(double JdUtc) : RenderCommand;
internal sealed record SetBortleScaleCommand(float BortleLevel) : RenderCommand;
internal sealed record SetCameraLookAtCommand(double AzDeg, double AltDeg, double FovDeg) : RenderCommand;
internal sealed record SetPointerCommand(bool Visible, double NormX, double NormY) : RenderCommand;
internal sealed record ExecJsonCommand(string JsonCommand) : RenderCommand;
internal sealed record StepFrameCommand(double DtSec) : RenderCommand;
internal sealed record SetViewportSizeCommand(int Width, int Height) : RenderCommand;
internal sealed record RenderRgba8ProbeCommand(int Width, int Height) : RenderCommand;

internal sealed record RenderFrameSnapshot(int Width, int Height, byte[] RgbaPixels);

internal sealed record RenderStatusSnapshot(
    bool IsNativeAvailable,
    bool IsHandleCreated,
    int LastResultCode,
    string StatusMessage,
    string LastNativeError,
    double Fps,
    MtkStateSnapshot? State);

internal sealed class RenderLoopWorker : IDisposable
{
    private readonly ConcurrentQueue<RenderCommand> _commandQueue = new();
    private readonly AutoResetEvent _signal = new(false);
    private readonly Thread _workerThread;
    private readonly string? _dataRoot;
    private readonly string? _astroCommonsPath;
    private volatile bool _stopRequested;
    private bool _disposed;
    private int _viewportWidth = 512;
    private int _viewportHeight = 512;
    private double _lastFps;
    private long _lastRenderTimestamp;

    public event Action<RenderStatusSnapshot>? StatusUpdated;
    public event Action<RenderFrameSnapshot>? FrameRendered;

    public RenderLoopWorker(string? dataRoot = null, string? astroCommonsPath = null)
    {
        _dataRoot = dataRoot;
        _astroCommonsPath = astroCommonsPath;
        _workerThread = new Thread(RunLoop)
        {
            Name = "MitakaCore.RenderThread",
            IsBackground = true,
        };
    }

    public void Start()
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        if (!_workerThread.IsAlive)
        {
            _workerThread.Start();
        }
    }

    public void Enqueue(RenderCommand command)
    {
        if (_disposed || _stopRequested)
        {
            return;
        }
        _commandQueue.Enqueue(command);
        _signal.Set();
    }

    private void RunLoop()
    {
        nint handle = nint.Zero;
        bool nativeAvailable = false;

        try
        {
            handle = MitakaCoreNative.mtk_create(_dataRoot, _astroCommonsPath);
            nativeAvailable = true;

            if (handle == nint.Zero)
            {
                string err = MitakaCoreNative.GetLastErrorString(nint.Zero);
                Publish(new RenderStatusSnapshot(
                    IsNativeAvailable: true,
                    IsHandleCreated: false,
                    LastResultCode: (int)MtkErrorCode.Internal,
                    StatusMessage: $"MitakaCore ハンドル生成に失敗しました: {err}",
                    LastNativeError: err,
                    Fps: 0.0,
                    State: null));
                return;
            }

            PublishSnapshot(handle, (int)MtkErrorCode.Ok, "MitakaCore レンダースレッドを初期化しました");
            RenderPreviewFrame(handle, _viewportWidth, _viewportHeight, "初期プレビュー描画");

            while (!_stopRequested)
            {
                bool processedAny = false;
                bool needsRender = false;
                int renderWidth = _viewportWidth;
                int renderHeight = _viewportHeight;
                string renderLabel = "プレビュー描画";

                while (_commandQueue.TryDequeue(out RenderCommand? command))
                {
                    processedAny = true;
                    if (ExecuteCommand(handle, command, ref renderWidth, ref renderHeight, ref renderLabel))
                    {
                        needsRender = true;
                    }
                }

                if (needsRender)
                {
                    RenderPreviewFrame(handle, renderWidth, renderHeight, renderLabel);
                }

                if (!processedAny)
                {
                    _signal.WaitOne(16);
                }
            }
        }
        catch (DllNotFoundException)
        {
            Publish(new RenderStatusSnapshot(
                IsNativeAvailable: false,
                IsHandleCreated: false,
                LastResultCode: (int)MtkErrorCode.NotConnected,
                StatusMessage: "MitakaCore.dll が見つかりません（ビルド・配置後に再起動してください）",
                LastNativeError: "DllNotFoundException",
                Fps: 0.0,
                State: null));
        }
        catch (EntryPointNotFoundException ex)
        {
            Publish(new RenderStatusSnapshot(
                IsNativeAvailable: false,
                IsHandleCreated: false,
                LastResultCode: (int)MtkErrorCode.NotConnected,
                StatusMessage: $"MitakaCore.dll の C-ABI エントリポイントが一致しません: {ex.Message}",
                LastNativeError: ex.Message,
                Fps: 0.0,
                State: null));
        }
        catch (BadImageFormatException ex)
        {
            Publish(new RenderStatusSnapshot(
                IsNativeAvailable: false,
                IsHandleCreated: false,
                LastResultCode: (int)MtkErrorCode.Internal,
                StatusMessage: $"MitakaCore.dll のアーキテクチャが一致しません（x64 / ARM64 を確認）: {ex.Message}",
                LastNativeError: ex.Message,
                Fps: 0.0,
                State: null));
        }
        finally
        {
            if (nativeAvailable && handle != nint.Zero)
            {
                try
                {
                    MitakaCoreNative.mtk_destroy(handle);
                }
                catch
                {
                    // 終了時のネイティブ破棄失敗はアプリ終了を妨げない
                }
            }
        }
    }

    private bool ExecuteCommand(
        nint handle,
        RenderCommand command,
        ref int renderWidth,
        ref int renderHeight,
        ref string renderLabel)
    {
        int rc;
        string actionLabel;
        bool triggersRender = false;

        switch (command)
        {
            case SetProjectionModeCommand c:
                rc = MitakaCoreNative.mtk_set_projection_mode(handle, c.Mode);
                actionLabel = "投影モード切替";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                break;

            case SetDomeConfigCommand c:
                MtkDomeConfig cfg = c.Config;
                rc = MitakaCoreNative.mtk_set_dome_config(handle, in cfg);
                actionLabel = "ドーム設定更新";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                break;

            case LoadWarpMeshCommand c:
                rc = MitakaCoreNative.mtk_load_warp_mesh(handle, c.MeshFilePath);
                actionLabel = $"ワーピングメッシュ読込 ({c.MeshFilePath})";
                break;

            case SetLayerFlagsCommand c:
                MtkLayerFlags flags = c.Flags;
                rc = MitakaCoreNative.mtk_set_layer_flags(handle, in flags);
                actionLabel = "表示レイヤー更新";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                break;

            case SetObserverCommand c:
                rc = MitakaCoreNative.mtk_set_observer(handle, c.LatDeg, c.LonDeg, c.AltM);
                actionLabel = "観測地更新";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                break;

            case SetJdCommand c:
                rc = MitakaCoreNative.mtk_set_jd(handle, c.JdUtc);
                actionLabel = "ユリウス日更新";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                break;

            case SetBortleScaleCommand c:
                rc = MitakaCoreNative.mtk_set_bortle_scale(handle, c.BortleLevel);
                actionLabel = "光害（ボートルスケール）更新";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                break;

            case SetCameraLookAtCommand c:
                rc = MitakaCoreNative.mtk_set_camera_look_at(handle, c.AzDeg, c.AltDeg, c.FovDeg);
                actionLabel = "カメラ姿勢更新";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                break;

            case SetPointerCommand c:
                rc = MitakaCoreNative.mtk_set_pointer(handle, c.Visible ? (byte)1 : (byte)0, c.NormX, c.NormY);
                actionLabel = "仮想ポインター更新";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                break;

            case ExecJsonCommand c:
                rc = MitakaCoreNative.mtk_exec_json_command(handle, c.JsonCommand);
                actionLabel = "JSON コマンド実行";
                break;

            case StepFrameCommand c:
                rc = MitakaCoreNative.mtk_step_frame(handle, c.DtSec);
                actionLabel = "フレーム進行";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                break;

            case SetViewportSizeCommand c:
                _viewportWidth = Math.Clamp(c.Width, 64, 1024);
                _viewportHeight = Math.Clamp(c.Height, 64, 1024);
                renderWidth = _viewportWidth;
                renderHeight = _viewportHeight;
                return true;

            case RenderRgba8ProbeCommand c:
                renderWidth = Math.Clamp(c.Width, 64, 1024);
                renderHeight = Math.Clamp(c.Height, 64, 1024);
                renderLabel = $"RGBA8 描画 ({renderWidth}x{renderHeight})";
                return true;

            default:
                return false;
        }

        string detail = MitakaCoreNative.GetLastErrorString(handle);
        string message = rc == (int)MtkErrorCode.Ok
            ? $"{actionLabel}: 成功"
            : $"{actionLabel}: {MitakaCoreNative.FormatErrorJapanese(rc, detail)}";

        PublishSnapshot(handle, rc, message);
        return triggersRender;
    }

    private void RenderPreviewFrame(nint handle, int requestedWidth, int requestedHeight, string label)
    {
        int w = Math.Clamp(requestedWidth, 64, 1024);
        int h = Math.Clamp(requestedHeight, 64, 1024);
        byte[] buffer = new byte[w * h * 4];
        int rc = MitakaCoreNative.mtk_render_rgba8(handle, buffer, w, h);

        if (rc == (int)MtkErrorCode.Ok)
        {
            long now = Stopwatch.GetTimestamp();
            if (_lastRenderTimestamp != 0)
            {
                double elapsed = (now - _lastRenderTimestamp) / (double)Stopwatch.Frequency;
                if (elapsed > 1e-6)
                {
                    _lastFps = 1.0 / elapsed;
                }
            }
            _lastRenderTimestamp = now;

            FrameRendered?.Invoke(new RenderFrameSnapshot(w, h, buffer));
            PublishSnapshot(handle, rc, $"{label} ({w}x{h}): 成功");
        }
        else
        {
            string detail = MitakaCoreNative.GetLastErrorString(handle);
            PublishSnapshot(handle, rc, $"{label}: {MitakaCoreNative.FormatErrorJapanese(rc, detail)}");
        }
    }

    private void PublishSnapshot(nint handle, int resultCode, string message)
    {
        MtkStateSnapshot? snapshot = null;
        if (MitakaCoreNative.mtk_get_state_snapshot(handle, out MtkStateSnapshot raw) == (int)MtkErrorCode.Ok)
        {
            snapshot = raw;
        }

        string lastErr = MitakaCoreNative.GetLastErrorString(handle);
        Publish(new RenderStatusSnapshot(
            IsNativeAvailable: true,
            IsHandleCreated: true,
            LastResultCode: resultCode,
            StatusMessage: message,
            LastNativeError: lastErr,
            Fps: _lastFps,
            State: snapshot));
    }

    private void Publish(RenderStatusSnapshot snapshot)
    {
        StatusUpdated?.Invoke(snapshot);
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }
        _disposed = true;
        _stopRequested = true;
        _signal.Set();
        if (_workerThread.IsAlive)
        {
            _workerThread.Join(TimeSpan.FromSeconds(2));
        }
        _signal.Dispose();
    }
}
