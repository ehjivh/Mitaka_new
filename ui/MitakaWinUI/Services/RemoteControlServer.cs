// Mitaka_new — TCP/UDP 外部制御受け口骨格（SPEC_v2 Phase 3）
//
// 既定は OFF（ソケットを開かない）。
// 有効化時はループバック (127.0.0.1) のみで待ち受け、受信した JSON コマンドを
// RenderLoopWorker のキュー経由で mtk_exec_json_command へ渡す（ADR-002 遵守）。

using System;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using MitakaWinUI.Interop;
using MitakaWinUI.Rendering;

namespace MitakaWinUI.Services;

internal sealed class RemoteControlServer : IDisposable
{
    private const int MaxPayloadBytes = 64 * 1024;
    private readonly Action<ExecJsonCommand> _enqueueCommand;
    private readonly object _gate = new();

    private CancellationTokenSource? _cts;
    private TcpListener? _tcpListener;
    private UdpClient? _udpClient;
    private bool _isRunning;
    private bool _disposed;

    public bool IsRunning
    {
        get
        {
            lock (_gate)
            {
                return _isRunning;
            }
        }
    }

    public int TcpPort { get; private set; } = 19570;
    public int UdpPort { get; private set; } = 19571;

    public event Action<string>? StatusChanged;

    public RemoteControlServer(Action<ExecJsonCommand> enqueueCommand)
    {
        _enqueueCommand = enqueueCommand ?? throw new ArgumentNullException(nameof(enqueueCommand));
    }

    public void Start(int tcpPort, int udpPort)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);

        if (tcpPort < 1024 || tcpPort > 65535)
        {
            throw new ArgumentOutOfRangeException(nameof(tcpPort), "TCP ポートは 1024〜65535 の範囲で指定してください。");
        }
        if (udpPort < 1024 || udpPort > 65535)
        {
            throw new ArgumentOutOfRangeException(nameof(udpPort), "UDP ポートは 1024〜65535 の範囲で指定してください。");
        }

        lock (_gate)
        {
            StopLocked(notify: false);

            var cts = new CancellationTokenSource();
            TcpListener? tcpListener = null;
            UdpClient? udpClient = null;

            try
            {
                tcpListener = new TcpListener(IPAddress.Loopback, tcpPort);
                tcpListener.Start();

                udpClient = new UdpClient(new IPEndPoint(IPAddress.Loopback, udpPort));

                _cts = cts;
                _tcpListener = tcpListener;
                _udpClient = udpClient;
                TcpPort = tcpPort;
                UdpPort = udpPort;
                _isRunning = true;

                CancellationToken token = cts.Token;
                _ = Task.Run(() => RunTcpAcceptLoopAsync(tcpListener, token), token);
                _ = Task.Run(() => RunUdpReceiveLoopAsync(udpClient, token), token);
            }
            catch
            {
                try { tcpListener?.Stop(); } catch { }
                try { udpClient?.Dispose(); } catch { }
                cts.Dispose();
                throw;
            }
        }

        StatusChanged?.Invoke($"待受中: 127.0.0.1 TCP:{tcpPort} / UDP:{udpPort}");
    }

    public void Stop()
    {
        bool wasRunning;
        lock (_gate)
        {
            wasRunning = _isRunning;
            StopLocked(notify: false);
        }

        if (wasRunning)
        {
            StatusChanged?.Invoke("停止（既定 OFF）");
        }
    }

    private void StopLocked(bool notify)
    {
        _isRunning = false;

        if (_cts is not null)
        {
            try { _cts.Cancel(); } catch { }
        }
        if (_tcpListener is not null)
        {
            try { _tcpListener.Stop(); } catch { }
            _tcpListener = null;
        }
        if (_udpClient is not null)
        {
            try { _udpClient.Close(); } catch { }
            try { _udpClient.Dispose(); } catch { }
            _udpClient = null;
        }
        if (_cts is not null)
        {
            try { _cts.Dispose(); } catch { }
            _cts = null;
        }

        if (notify)
        {
            StatusChanged?.Invoke("停止（既定 OFF）");
        }
    }

    private async Task RunTcpAcceptLoopAsync(TcpListener listener, CancellationToken ct)
    {
        while (!ct.IsCancellationRequested)
        {
            TcpClient client;
            try
            {
                client = await listener.AcceptTcpClientAsync(ct).ConfigureAwait(false);
            }
            catch (OperationCanceledException)
            {
                break;
            }
            catch (ObjectDisposedException)
            {
                break;
            }
            catch (SocketException)
            {
                if (ct.IsCancellationRequested)
                {
                    break;
                }
                continue;
            }

            _ = Task.Run(() => HandleTcpClientAsync(client, ct), ct);
        }
    }

    private async Task HandleTcpClientAsync(TcpClient client, CancellationToken ct)
    {
        using (client)
        {
            try
            {
                using NetworkStream stream = client.GetStream();
                using var writer = new StreamWriter(stream, new UTF8Encoding(false), leaveOpen: true)
                {
                    AutoFlush = true,
                    NewLine = "\n",
                };

                while (!ct.IsCancellationRequested)
                {
                    string? line = await ReadBoundedLineAsync(stream, MaxPayloadBytes, ct).ConfigureAwait(false);
                    if (line is null)
                    {
                        break;
                    }

                    string trimmed = line.Trim();
                    if (trimmed.Length == 0)
                    {
                        continue;
                    }

                    var tcs = new TaskCompletionSource<JsonCommandResult>(TaskCreationOptions.RunContinuationsAsynchronously);
                    _enqueueCommand(new ExecJsonCommand(trimmed, Source: "TCP", Completion: tcs));

                    JsonCommandResult result;
                    try
                    {
                        result = await tcs.Task.WaitAsync(TimeSpan.FromSeconds(2), ct).ConfigureAwait(false);
                    }
                    catch (TimeoutException)
                    {
                        result = new JsonCommandResult(
                            Succeeded: false,
                            ErrorCode: (int)MtkErrorCode.Internal,
                            Message: "コマンド実行がタイムアウトしました",
                            NativeError: "Timeout",
                            Source: "TCP",
                            TimestampUtc: DateTimeOffset.UtcNow);
                    }

                    string responseJson = JsonSerializer.Serialize(new
                    {
                        ok = result.Succeeded,
                        code = result.ErrorCode,
                        error = result.Succeeded ? string.Empty : result.NativeError,
                    });
                    await writer.WriteLineAsync(responseJson).ConfigureAwait(false);
                }
            }
            catch (OperationCanceledException)
            {
                // 正常終了
            }
            catch (IOException)
            {
                // クライアント切断・サイズ超過
            }
            catch (ObjectDisposedException)
            {
                // サーバ停止
            }
        }
    }

    private static async Task<string?> ReadBoundedLineAsync(NetworkStream stream, int maxBytes, CancellationToken ct)
    {
        byte[] oneByte = new byte[1];
        using var ms = new MemoryStream();

        while (true)
        {
            int read = await stream.ReadAsync(oneByte.AsMemory(0, 1), ct).ConfigureAwait(false);
            if (read == 0)
            {
                return ms.Length == 0 ? null : Encoding.UTF8.GetString(ms.ToArray());
            }

            byte b = oneByte[0];
            if (b == (byte)'\n')
            {
                return Encoding.UTF8.GetString(ms.ToArray());
            }
            if (b != (byte)'\r')
            {
                if (ms.Length >= maxBytes)
                {
                    throw new IOException("Payload exceeded maximum line length");
                }
                ms.WriteByte(b);
            }
        }
    }

    private async Task RunUdpReceiveLoopAsync(UdpClient udpClient, CancellationToken ct)
    {
        while (!ct.IsCancellationRequested)
        {
            UdpReceiveResult received;
            try
            {
                received = await udpClient.ReceiveAsync(ct).ConfigureAwait(false);
            }
            catch (OperationCanceledException)
            {
                break;
            }
            catch (ObjectDisposedException)
            {
                break;
            }
            catch (SocketException)
            {
                if (ct.IsCancellationRequested)
                {
                    break;
                }
                continue;
            }

            if (received.Buffer.Length == 0 || received.Buffer.Length > MaxPayloadBytes)
            {
                continue;
            }

            string payload = Encoding.UTF8.GetString(received.Buffer).Trim();
            if (payload.Length == 0)
            {
                continue;
            }

            _enqueueCommand(new ExecJsonCommand(payload, Source: "UDP"));
        }
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }
        _disposed = true;
        lock (_gate)
        {
            StopLocked(notify: false);
        }
    }
}
