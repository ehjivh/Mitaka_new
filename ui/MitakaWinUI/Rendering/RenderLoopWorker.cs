// Mitaka_new — 専用レンダースレッド & イミュータブル状態コマンドキュー
//
// SPEC_v2 第5.1節 / docs/adr/ADR-002-render-thread-architecture.md:
// OpenGL コンテキストのスレッドアフィニティを厳守するため、MitakaCore の全呼び出しを
// 専用の単一スレッド (MitakaCore.RenderThread) へ集約する。

using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using MitakaWinUI.Interop;

namespace MitakaWinUI.Rendering;

internal sealed record JsonCommandResult(
    bool Succeeded,
    int ErrorCode,
    string Message,
    string NativeError,
    string Source,
    DateTimeOffset TimestampUtc);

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
internal sealed record ExecJsonCommand(
    string JsonCommand,
    string Source = "UI",
    TaskCompletionSource<JsonCommandResult>? Completion = null) : RenderCommand;
internal sealed record SetPlaybackStateCommand(bool IsPlaying, double TimeScale) : RenderCommand;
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
    private bool _isPlaying;
    private double _timeScale = 1.0;
    private long _lastPlaybackTick;

    public event Action<RenderStatusSnapshot>? StatusUpdated;
    public event Action<RenderFrameSnapshot>? FrameRendered;
    public event Action<JsonCommandResult>? JsonCommandExecuted;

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
            _lastPlaybackTick = Stopwatch.GetTimestamp();

            var batch = new List<RenderCommand>(32);

            while (!_stopRequested)
            {
                bool processedAny = false;
                bool needsRender = false;
                int renderWidth = _viewportWidth;
                int renderHeight = _viewportHeight;
                string renderLabel = "プレビュー描画";

                batch.Clear();
                while (_commandQueue.TryDequeue(out RenderCommand? command))
                {
                    // 直近の同種高頻度コマンドをコアレッシング（順序非依存の隣接分のみ）
                    if (batch.Count > 0 && CanCoalesceAdjacent(batch[batch.Count - 1], command))
                    {
                        batch[batch.Count - 1] = command;
                    }
                    else
                    {
                        batch.Add(command);
                    }
                }

                for (int i = 0; i < batch.Count; i++)
                {
                    processedAny = true;
                    if (ExecuteCommand(handle, batch[i], ref renderWidth, ref renderHeight, ref renderLabel))
                    {
                        needsRender = true;
                    }
                }

                if (_isPlaying)
                {
                    long nowTick = Stopwatch.GetTimestamp();
                    double elapsedSec = (nowTick - _lastPlaybackTick) / (double)Stopwatch.Frequency;
                    if (elapsedSec >= 0.015)
                    {
                        _lastPlaybackTick = nowTick;
                        double dt = Math.Clamp(elapsedSec, 0.0, 0.25) * _timeScale;
                        if (dt >= 0.0 && double.IsFinite(dt))
                        {
                            int stepRc = MitakaCoreNative.mtk_step_frame(handle, dt);
                            if (stepRc == (int)MtkErrorCode.Ok)
                            {
                                needsRender = true;
                            }
                        }
                    }
                }

                if (needsRender)
                {
                    RenderPreviewFrame(handle, renderWidth, renderHeight, renderLabel);
                }

                if (!processedAny && !needsRender)
                {
                    _signal.WaitOne(16);
                }
            }
        }
        catch (DllNotFoundException)
        {
            FailPendingJsonCommands((int)MtkErrorCode.NotConnected, "MitakaCore.dll が見つかりません", "DllNotFoundException");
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
            FailPendingJsonCommands((int)MtkErrorCode.NotConnected, $"C-ABI エントリポイント不一致: {ex.Message}", ex.Message);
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
            FailPendingJsonCommands((int)MtkErrorCode.Internal, $"アーキテクチャ不一致: {ex.Message}", ex.Message);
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
            FailPendingJsonCommands((int)MtkErrorCode.Internal, "レンダースレッド終了のため中断されました", "WorkerStopped");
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

    private static bool CanCoalesceAdjacent(RenderCommand prev, RenderCommand next)
    {
        return (prev is SetCameraLookAtCommand && next is SetCameraLookAtCommand)
            || (prev is SetPointerCommand && next is SetPointerCommand)
            || (prev is SetBortleScaleCommand && next is SetBortleScaleCommand)
            || (prev is SetViewportSizeCommand && next is SetViewportSizeCommand);
    }

    private void FailPendingJsonCommands(int errorCode, string message, string nativeError)
    {
        while (_commandQueue.TryDequeue(out RenderCommand? pending))
        {
            if (pending is ExecJsonCommand jsonCmd && jsonCmd.Completion is not null)
            {
                jsonCmd.Completion.TrySetResult(new JsonCommandResult(
                    Succeeded: false,
                    ErrorCode: errorCode,
                    Message: message,
                    NativeError: nativeError,
                    Source: jsonCmd.Source,
                    TimestampUtc: DateTimeOffset.UtcNow));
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
                actionLabel = $"JSON コマンド実行 ({c.Source})";
                triggersRender = (rc == (int)MtkErrorCode.Ok);
                {
                    string jsonErr = MitakaCoreNative.GetLastErrorString(handle);
                    string jsonMsg = rc == (int)MtkErrorCode.Ok
                        ? $"{actionLabel}: 成功"
                        : $"{actionLabel}: {MitakaCoreNative.FormatErrorJapanese(rc, jsonErr)}";
                    var result = new JsonCommandResult(
                        Succeeded: rc == (int)MtkErrorCode.Ok,
                        ErrorCode: rc,
                        Message: jsonMsg,
                        NativeError: jsonErr,
                        Source: c.Source,
                        TimestampUtc: DateTimeOffset.UtcNow);
                    c.Completion?.TrySetResult(result);
                    JsonCommandExecuted?.Invoke(result);
                }
                break;

            case SetPlaybackStateCommand c:
                _isPlaying = c.IsPlaying;
                _timeScale = Math.Clamp(c.TimeScale, 0.0, 86400.0);
                _lastPlaybackTick = Stopwatch.GetTimestamp();
                rc = (int)MtkErrorCode.Ok;
                actionLabel = _isPlaying ? $"連続再生開始 ({_timeScale:0.#}x)" : "連続再生停止";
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
