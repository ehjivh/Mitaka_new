using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media.Imaging;
using MitakaWinUI.Interop;
using MitakaWinUI.Rendering;
using MitakaWinUI.Services;
using Windows.Foundation;

namespace MitakaWinUI;

public sealed partial class MainWindow : Window
{
    private readonly RenderLoopWorker _worker;
    private readonly PresetManager _presetManager;
    private readonly RemoteControlServer _remoteServer;

    private DomeOutputWindow? _domeOutputWindow;
    private bool _isInitializingUi;
    private bool _isSyncingFromSnapshot;
    private bool _isDragging;
    private Point _lastPointerPos;
    private RenderFrameSnapshot? _pendingFrame;
    private int _frameDispatchQueued;
    private WriteableBitmap? _previewBitmap;
    private byte[] _bgraScratch = Array.Empty<byte>();
    private int _lastFrameWidth;
    private int _lastFrameHeight;
    private int _lastBgraByteCount;

    private MtkStateSnapshot? _latestSnapshot;
    private double _currentJdUtc = 2451545.0; // J2000.0
    private double _cameraAzDeg = 180.0;
    private double _cameraAltDeg = 30.0;
    private double _cameraFovDeg = 60.0;
    private double _timeScale = 1.0;

    public MainWindow()
    {
        _presetManager = new PresetManager();

        _isInitializingUi = true;
        InitializeComponent();
        RefreshPresetList();
        RefreshDisplayList();
        LoadRemoteControlSettingsIntoUi();
        _isInitializingUi = false;

        _worker = new RenderLoopWorker(
            dataRoot: AppContext.BaseDirectory,
            astroCommonsPath: ResolveAstroCommonsPath());
        _worker.StatusUpdated += Worker_StatusUpdated;
        _worker.FrameRendered += Worker_FrameRendered;
        _worker.JsonCommandExecuted += Worker_JsonCommandExecuted;

        // TCP/UDP 外部制御は既定 OFF（ユーザーが明示的に ON にした場合のみ開く）
        _remoteServer = new RemoteControlServer(cmd => _worker.Enqueue(cmd));
        _remoteServer.StatusChanged += RemoteServer_StatusChanged;

        _worker.Start();

        Closed += MainWindow_Closed;
        UpdateDateTimeDisplay();
        UpdateCameraDisplay();
    }

    private static string ResolveAstroCommonsPath()
    {
        string baseDir = AppContext.BaseDirectory;
        string[] directCandidates =
        {
            Path.Combine(baseDir, "assets", "astro_commons"),
            Path.Combine(baseDir, "external", "Astro_Commons"),
        };
        foreach (string candidate in directCandidates)
        {
            if (Directory.Exists(candidate))
            {
                return candidate;
            }
        }

        DirectoryInfo? dir = new(baseDir);
        while (dir is not null)
        {
            string candidate = Path.Combine(dir.FullName, "external", "Astro_Commons");
            if (Directory.Exists(candidate))
            {
                return candidate;
            }
            dir = dir.Parent;
        }

        return directCandidates[0];
    }

    private void LoadRemoteControlSettingsIntoUi()
    {
        RemoteControlSettings settings = _presetManager.LoadRemoteControlSettings();
        TcpPortNumberBox.Value = settings.TcpPort;
        UdpPortNumberBox.Value = settings.UdpPort;
        // 仕様: TCP/UDP 受け口は起動時の既定を OFF とし、勝手には開かない
        RemoteControlToggleSwitch.IsOn = false;
        RemoteControlStatusTextBlock.Text = "状態: 停止（既定 OFF）";
    }

    private void RefreshPresetList(string? selectName = null)
    {
        string? previous = selectName ?? (PresetComboBox.SelectedItem as string);
        List<string> names = _presetManager.ListPresetNames();
        PresetComboBox.Items.Clear();
        foreach (string name in names)
        {
            PresetComboBox.Items.Add(name);
        }

        if (!string.IsNullOrEmpty(previous))
        {
            for (int i = 0; i < PresetComboBox.Items.Count; i++)
            {
                if (string.Equals(PresetComboBox.Items[i] as string, previous, StringComparison.OrdinalIgnoreCase))
                {
                    PresetComboBox.SelectedIndex = i;
                    break;
                }
            }
        }
    }

    private void RefreshDisplayList()
    {
        ulong? prevTag = (DomeDisplayComboBox.SelectedItem as ComboBoxItem)?.Tag as ulong?;
        DomeDisplayComboBox.Items.Clear();
        DomeDisplayComboBox.Items.Add(new ComboBoxItem { Content = "自動（セカンダリ優先）", Tag = null });

        try
        {
            var displays = DisplayArea.FindAll();
            if (displays is not null)
            {
                for (int i = 0; i < displays.Count; i++)
                {
                    DisplayArea d = displays[i];
                    string primaryMark = d.IsPrimary ? " [主]" : " [副]";
                    string label = $"画面 {i + 1}{primaryMark} ({d.OuterBounds.Width}x{d.OuterBounds.Height})";
                    DomeDisplayComboBox.Items.Add(new ComboBoxItem
                    {
                        Content = label,
                        Tag = d.DisplayId.Value,
                    });
                }
            }
        }
        catch
        {
            // DisplayArea 列挙不可の環境では自動選択項目のみ維持する
        }

        int selectedIndex = 0;
        if (prevTag.HasValue)
        {
            for (int i = 1; i < DomeDisplayComboBox.Items.Count; i++)
            {
                if (DomeDisplayComboBox.Items[i] is ComboBoxItem item &&
                    item.Tag is ulong id &&
                    id == prevTag.Value)
                {
                    selectedIndex = i;
                    break;
                }
            }
        }
        DomeDisplayComboBox.SelectedIndex = selectedIndex;
    }

    private void DomeDisplayComboBox_DropDownOpened(object sender, object e)
    {
        RefreshDisplayList();
    }

    private void Worker_FrameRendered(RenderFrameSnapshot frame)
    {
        Interlocked.Exchange(ref _pendingFrame, frame);
        if (Interlocked.Exchange(ref _frameDispatchQueued, 1) == 0)
        {
            DispatcherQueue.TryEnqueue(ApplyPendingFrame);
        }
    }

    private void ApplyPendingFrame()
    {
        Interlocked.Exchange(ref _frameDispatchQueued, 0);
        RenderFrameSnapshot? frame = Interlocked.Exchange(ref _pendingFrame, null);
        if (frame is null || frame.Width <= 0 || frame.Height <= 0)
        {
            return;
        }

        int byteCount = frame.Width * frame.Height * 4;
        if (frame.RgbaPixels.Length < byteCount)
        {
            return;
        }

        if (_previewBitmap is null || _previewBitmap.PixelWidth != frame.Width || _previewBitmap.PixelHeight != frame.Height)
        {
            _previewBitmap = new WriteableBitmap(frame.Width, frame.Height);
            PreviewImage.Source = _previewBitmap;
        }

        if (_bgraScratch.Length < byteCount)
        {
            _bgraScratch = new byte[byteCount];
        }

        byte[] src = frame.RgbaPixels;
        byte[] dst = _bgraScratch;
        for (int i = 0; i < byteCount; i += 4)
        {
            dst[i + 0] = src[i + 2]; // B
            dst[i + 1] = src[i + 1]; // G
            dst[i + 2] = src[i + 0]; // R
            dst[i + 3] = src[i + 3]; // A
        }

        _lastFrameWidth = frame.Width;
        _lastFrameHeight = frame.Height;
        _lastBgraByteCount = byteCount;

        using (Stream pixelStream = _previewBitmap.PixelBuffer.AsStream())
        {
            pixelStream.Position = 0;
            pixelStream.Write(dst, 0, byteCount);
        }

        _previewBitmap.Invalidate();
        PreviewOverlayBorder.Visibility = Visibility.Collapsed;

        // メインウィンドウと同一フレームをドーム出力ウィンドウへ同期反映
        _domeOutputWindow?.UpdateBgraFrame(frame.Width, frame.Height, dst, byteCount);
    }

    private void Viewport_SizeChanged(object sender, SizeChangedEventArgs e)
    {
        int w = Math.Max(64, (int)Math.Round(e.NewSize.Width));
        int h = Math.Max(64, (int)Math.Round(e.NewSize.Height));
        _worker.Enqueue(new SetViewportSizeCommand(w, h));
    }

    private void Worker_StatusUpdated(RenderStatusSnapshot snapshot)
    {
        DispatcherQueue.TryEnqueue(() =>
        {
            StatusTextBlock.Text = $"状態: {snapshot.StatusMessage}";
            FpsTextBlock.Text = snapshot.Fps > 0.0 ? $"FPS: {snapshot.Fps:0.0}" : "FPS: --";

            if (!snapshot.IsNativeAvailable)
            {
                CoreStateTextBlock.Text = "MitakaCore: DLL 未配置／不一致";
                return;
            }

            CoreStateTextBlock.Text = snapshot.IsHandleCreated
                ? "MitakaCore: 接続済み（専用スレッド）"
                : "MitakaCore: 初期化失敗";

            if (snapshot.State is MtkStateSnapshot st)
            {
                _latestSnapshot = st;
                SyncUiFromSnapshot(st);
            }
        });
    }

    private void SyncUiFromSnapshot(MtkStateSnapshot st)
    {
        _isSyncingFromSnapshot = true;
        try
        {
            _currentJdUtc = st.JdUtc;
            _cameraAzDeg = st.CameraAzDeg;
            _cameraAltDeg = st.CameraAltDeg;
            _cameraFovDeg = st.CameraFovDeg;
            UpdateDateTimeDisplay();
            UpdateCameraDisplay();

            int targetProjIndex = st.ProjectionMode switch
            {
                MtkProjectionMode.DomeFisheye => 1,
                MtkProjectionMode.DomeWarped => 2,
                _ => 0,
            };
            if (ProjectionModeComboBox.SelectedIndex != targetProjIndex)
            {
                ProjectionModeComboBox.SelectedIndex = targetProjIndex;
            }

            if (JdNumberBox.FocusState == FocusState.Unfocused)
            {
                JdNumberBox.Value = st.JdUtc;
            }
            if (LatNumberBox.FocusState == FocusState.Unfocused)
            {
                LatNumberBox.Value = st.ObserverLatDeg;
            }
            if (LonNumberBox.FocusState == FocusState.Unfocused)
            {
                LonNumberBox.Value = st.ObserverLonDeg;
            }
            if (AltNumberBox.FocusState == FocusState.Unfocused)
            {
                AltNumberBox.Value = st.ObserverAltM;
            }

            BortleSlider.Value = st.BortleScale;
            BortleValueTextBlock.Text = $"ボートルスケール: {st.BortleScale:0.0}";

            if (DomeFovNumberBox.FocusState == FocusState.Unfocused)
            {
                DomeFovNumberBox.Value = st.DomeConfig.FovDeg;
            }
            if (DomeTiltNumberBox.FocusState == FocusState.Unfocused)
            {
                DomeTiltNumberBox.Value = st.DomeConfig.TiltDeg;
            }
            if (DomeCenterXNumberBox.FocusState == FocusState.Unfocused)
            {
                DomeCenterXNumberBox.Value = st.DomeConfig.CenterX;
            }
            if (DomeCenterYNumberBox.FocusState == FocusState.Unfocused)
            {
                DomeCenterYNumberBox.Value = st.DomeConfig.CenterY;
            }
            if (DomeWidthNumberBox.FocusState == FocusState.Unfocused)
            {
                DomeWidthNumberBox.Value = st.DomeConfig.OutputWidth;
            }
            if (DomeHeightNumberBox.FocusState == FocusState.Unfocused)
            {
                DomeHeightNumberBox.Value = st.DomeConfig.OutputHeight;
            }

            LayerCnstLines.IsOn = st.LayerFlags.ConstellationLines != 0;
            LayerCnstBounds.IsOn = st.LayerFlags.ConstellationBounds != 0;
            LayerCnstLabels.IsOn = st.LayerFlags.ConstellationLabels != 0;
            LayerCnstArt.IsOn = st.LayerFlags.ConstellationArt != 0;
            LayerEqGrid.IsOn = st.LayerFlags.EqGrid != 0;
            LayerAzGrid.IsOn = st.LayerFlags.AzGrid != 0;
            LayerEcliptic.IsOn = st.LayerFlags.EclipticLine != 0;
            LayerAtmosphere.IsOn = st.LayerFlags.Atmosphere != 0;
            LayerMilkyWay.IsOn = st.LayerFlags.MilkyWay != 0;
            LayerLandscape.IsOn = st.LayerFlags.Landscape != 0;
        }
        finally
        {
            _isSyncingFromSnapshot = false;
        }
    }

    private void Worker_JsonCommandExecuted(JsonCommandResult result)
    {
        DispatcherQueue.TryEnqueue(() =>
        {
            string tag = result.Succeeded ? "OK" : $"ERR({result.ErrorCode})";
            string time = result.TimestampUtc.ToLocalTime().ToString("HH:mm:ss");
            JsonResultTextBox.Text = $"[{time}] [{result.Source}] {tag}\n{result.Message}";
        });
    }

    private void RemoteServer_StatusChanged(string status)
    {
        DispatcherQueue.TryEnqueue(() =>
        {
            RemoteControlStatusTextBlock.Text = $"状態: {status}";
        });
    }

    private void LeftDrawerToggle_Click(object sender, RoutedEventArgs e)
    {
        LeftDrawerPanel.Visibility = LeftDrawerToggle.IsChecked == true
            ? Visibility.Visible
            : Visibility.Collapsed;
    }

    private void BottomDrawerToggle_Click(object sender, RoutedEventArgs e)
    {
        BottomDrawerPanel.Visibility = BottomDrawerToggle.IsChecked == true
            ? Visibility.Visible
            : Visibility.Collapsed;
    }

    private void ProjectionModeComboBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_isInitializingUi || _isSyncingFromSnapshot || ProjectionModeComboBox.SelectedItem is not ComboBoxItem item)
        {
            return;
        }

        MtkProjectionMode mode = item.Tag?.ToString() switch
        {
            "DomeFisheye" => MtkProjectionMode.DomeFisheye,
            "DomeWarped" => MtkProjectionMode.DomeWarped,
            _ => MtkProjectionMode.Perspective,
        };
        _worker.Enqueue(new SetProjectionModeCommand(mode));
    }

    private void PresetComboBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_isInitializingUi || PresetComboBox.SelectedItem is not string selectedName)
        {
            return;
        }
        PresetNameTextBox.Text = selectedName;
    }

    private void SavePresetButton_Click(object sender, RoutedEventArgs e)
    {
        if (_latestSnapshot is not MtkStateSnapshot snapshot)
        {
            StatusTextBlock.Text = "状態: プリセット保存に失敗（MitakaCore の状態未取得）";
            return;
        }

        try
        {
            string name = PresetManager.SanitizePresetName(PresetNameTextBox.Text);
            string savedPath = _presetManager.SavePreset(name, snapshot);
            PresetNameTextBox.Text = name;
            RefreshPresetList(selectName: name);
            StatusTextBlock.Text = $"状態: プリセット「{name}」を保存しました ({savedPath})";
        }
        catch (Exception ex)
        {
            StatusTextBlock.Text = $"状態: プリセット保存に失敗しました: {ex.Message}";
        }
    }

    private void LoadPresetButton_Click(object sender, RoutedEventArgs e)
    {
        string rawName = string.IsNullOrWhiteSpace(PresetNameTextBox.Text)
            ? (PresetComboBox.SelectedItem as string ?? "default")
            : PresetNameTextBox.Text;

        try
        {
            PresetData preset = _presetManager.LoadPreset(rawName);
            string batchJson = PresetManager.BuildBatchCommandJson(preset);
            _worker.Enqueue(new ExecJsonCommand(batchJson, Source: $"Preset:{preset.Name}"));
            StatusTextBlock.Text = $"状態: プリセット「{preset.Name}」の適用を要求しました";
        }
        catch (Exception ex)
        {
            StatusTextBlock.Text = $"状態: プリセット読込に失敗しました: {ex.Message}";
        }
    }

    private void StepMinusDayButton_Click(object sender, RoutedEventArgs e) => ShiftJd(-1.0);
    private void StepMinusHourButton_Click(object sender, RoutedEventArgs e) => ShiftJd(-1.0 / 24.0);
    private void StepPlusHourButton_Click(object sender, RoutedEventArgs e) => ShiftJd(1.0 / 24.0);
    private void StepPlusDayButton_Click(object sender, RoutedEventArgs e) => ShiftJd(1.0);

    private void ShiftJd(double deltaDays)
    {
        _currentJdUtc += deltaDays;
        UpdateDateTimeDisplay();
        _worker.Enqueue(new SetJdCommand(_currentJdUtc));
    }

    private void ApplyJdButton_Click(object sender, RoutedEventArgs e)
    {
        if (!double.IsFinite(JdNumberBox.Value))
        {
            StatusTextBlock.Text = "状態: ユリウス日が数値ではありません";
            return;
        }
        _currentJdUtc = JdNumberBox.Value;
        UpdateDateTimeDisplay();
        _worker.Enqueue(new SetJdCommand(_currentJdUtc));
    }

    private void ApplyCurrentTimeButton_Click(object sender, RoutedEventArgs e)
    {
        _currentJdUtc = DateTimeToJd(DateTime.UtcNow);
        UpdateDateTimeDisplay();
        _worker.Enqueue(new SetJdCommand(_currentJdUtc));
    }

    private void TimeSpeedComboBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_isInitializingUi || TimeSpeedComboBox.SelectedItem is not ComboBoxItem item)
        {
            return;
        }

        if (double.TryParse(item.Tag?.ToString(), out double scale))
        {
            _timeScale = scale;
            if (PlaybackToggleButton.IsChecked == true)
            {
                _worker.Enqueue(new SetPlaybackStateCommand(IsPlaying: true, TimeScale: _timeScale));
            }
        }
    }

    private void PlaybackToggleButton_Click(object sender, RoutedEventArgs e)
    {
        bool playing = PlaybackToggleButton.IsChecked == true;
        _worker.Enqueue(new SetPlaybackStateCommand(IsPlaying: playing, TimeScale: _timeScale));
    }

    private void ObserverPresetComboBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_isInitializingUi || _isSyncingFromSnapshot || ObserverPresetComboBox.SelectedItem is not ComboBoxItem item)
        {
            return;
        }

        (double lat, double lon, double alt) = item.Tag?.ToString() switch
        {
            "Tokyo" => (35.6812, 139.7671, 40.0),
            "MaunaKea" => (19.8207, -155.4681, 4207.0),
            "Atacama" => (-23.0290, -67.7550, 5058.0),
            _ => (35.6725, 139.54125, 58.0), // 三鷹（国立天文台）
        };

        LatNumberBox.Value = lat;
        LonNumberBox.Value = lon;
        AltNumberBox.Value = alt;
        _worker.Enqueue(new SetObserverCommand(lat, lon, alt));
    }

    private void ApplyObserverButton_Click(object sender, RoutedEventArgs e)
    {
        _worker.Enqueue(new SetObserverCommand(LatNumberBox.Value, LonNumberBox.Value, AltNumberBox.Value));
    }

    private void BortleSlider_ValueChanged(object sender, RangeBaseValueChangedEventArgs e)
    {
        if (_isInitializingUi || _isSyncingFromSnapshot)
        {
            return;
        }
        BortleValueTextBlock.Text = $"ボートルスケール: {e.NewValue:0.0}";
        _worker.Enqueue(new SetBortleScaleCommand((float)e.NewValue));
    }

    private void ApplyDomeConfigButton_Click(object sender, RoutedEventArgs e)
    {
        MtkDomeConfig cfg = new()
        {
            FovDeg = DomeFovNumberBox.Value,
            TiltDeg = DomeTiltNumberBox.Value,
            CenterX = DomeCenterXNumberBox.Value,
            CenterY = DomeCenterYNumberBox.Value,
            OutputWidth = (int)Math.Round(DomeWidthNumberBox.Value),
            OutputHeight = (int)Math.Round(DomeHeightNumberBox.Value),
        };
        _worker.Enqueue(new SetDomeConfigCommand(cfg));
    }

    private void LayerToggle_Toggled(object sender, RoutedEventArgs e)
    {
        if (_isInitializingUi || _isSyncingFromSnapshot)
        {
            return;
        }

        MtkLayerFlags flags = new()
        {
            ConstellationLines = LayerCnstLines.IsOn ? (byte)1 : (byte)0,
            ConstellationBounds = LayerCnstBounds.IsOn ? (byte)1 : (byte)0,
            ConstellationLabels = LayerCnstLabels.IsOn ? (byte)1 : (byte)0,
            ConstellationArt = LayerCnstArt.IsOn ? (byte)1 : (byte)0,
            EqGrid = LayerEqGrid.IsOn ? (byte)1 : (byte)0,
            AzGrid = LayerAzGrid.IsOn ? (byte)1 : (byte)0,
            EclipticLine = LayerEcliptic.IsOn ? (byte)1 : (byte)0,
            Atmosphere = LayerAtmosphere.IsOn ? (byte)1 : (byte)0,
            MilkyWay = LayerMilkyWay.IsOn ? (byte)1 : (byte)0,
            Landscape = LayerLandscape.IsOn ? (byte)1 : (byte)0,
        };
        _worker.Enqueue(new SetLayerFlagsCommand(flags));
    }

    private void RemoteControlToggleSwitch_Toggled(object sender, RoutedEventArgs e)
    {
        if (_isInitializingUi)
        {
            return;
        }

        int tcpPort = Math.Clamp((int)Math.Round(TcpPortNumberBox.Value), 1024, 65535);
        int udpPort = Math.Clamp((int)Math.Round(UdpPortNumberBox.Value), 1024, 65535);
        TcpPortNumberBox.Value = tcpPort;
        UdpPortNumberBox.Value = udpPort;

        if (RemoteControlToggleSwitch.IsOn)
        {
            try
            {
                _remoteServer.Start(tcpPort, udpPort);
                TcpPortNumberBox.IsEnabled = false;
                UdpPortNumberBox.IsEnabled = false;
                _presetManager.SaveRemoteControlSettings(new RemoteControlSettings
                {
                    Enabled = true,
                    TcpPort = tcpPort,
                    UdpPort = udpPort,
                });
            }
            catch (Exception ex)
            {
                _isInitializingUi = true;
                try
                {
                    RemoteControlToggleSwitch.IsOn = false;
                }
                finally
                {
                    _isInitializingUi = false;
                }
                TcpPortNumberBox.IsEnabled = true;
                UdpPortNumberBox.IsEnabled = true;
                RemoteControlStatusTextBlock.Text = $"状態: 開始失敗 ({ex.Message})";
            }
        }
        else
        {
            _remoteServer.Stop();
            TcpPortNumberBox.IsEnabled = true;
            UdpPortNumberBox.IsEnabled = true;
            try
            {
                _presetManager.SaveRemoteControlSettings(new RemoteControlSettings
                {
                    Enabled = false,
                    TcpPort = tcpPort,
                    UdpPort = udpPort,
                });
            }
            catch
            {
                // 設定保存失敗時も停止状態を維持する
            }
        }
    }

    private void DomeOutputButton_Click(object sender, RoutedEventArgs e)
    {
        if (_domeOutputWindow is not null)
        {
            _domeOutputWindow.Close();
            _domeOutputWindow = null;
            DomeOutputButton.Content = "ドーム出力を開く";
            return;
        }

        ulong? selectedDisplayId = (DomeDisplayComboBox.SelectedItem as ComboBoxItem)?.Tag as ulong?;
        _domeOutputWindow = new DomeOutputWindow(selectedDisplayId);
        _domeOutputWindow.Closed += (_, _) =>
        {
            _domeOutputWindow = null;
            DomeOutputButton.Content = "ドーム出力を開く";
        };
        _domeOutputWindow.Activate();

        if (_lastBgraByteCount > 0 && _lastFrameWidth > 0 && _lastFrameHeight > 0)
        {
            _domeOutputWindow.UpdateBgraFrame(_lastFrameWidth, _lastFrameHeight, _bgraScratch, _lastBgraByteCount);
        }

        DomeOutputButton.Content = "ドーム出力を閉じる";
    }

    private void PresetSouthButton_Click(object sender, RoutedEventArgs e) => ApplyCamera(180.0, 35.0, 60.0);
    private void PresetZenithButton_Click(object sender, RoutedEventArgs e) => ApplyCamera(180.0, 90.0, 90.0);
    private void PresetPolarisButton_Click(object sender, RoutedEventArgs e) => ApplyCamera(0.0, Math.Clamp(LatNumberBox.Value, -90.0, 90.0), 60.0);

    private void ApplyCamera(double azDeg, double altDeg, double fovDeg)
    {
        _cameraAzDeg = ((azDeg % 360.0) + 360.0) % 360.0;
        _cameraAltDeg = Math.Clamp(altDeg, -90.0, 90.0);
        _cameraFovDeg = Math.Clamp(fovDeg, 1.0, 179.0);
        UpdateCameraDisplay();
        _worker.Enqueue(new SetCameraLookAtCommand(_cameraAzDeg, _cameraAltDeg, _cameraFovDeg));
    }

    private void JsonTemplateComboBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_isInitializingUi || JsonTemplateComboBox.SelectedItem is not ComboBoxItem item)
        {
            return;
        }

        string? sample = item.Tag?.ToString() switch
        {
            "dome_fisheye" => "{\"cmd\":\"set_projection_mode\",\"mode\":\"dome_fisheye\"}",
            "perspective" => "{\"cmd\":\"set_projection_mode\",\"mode\":\"perspective\"}",
            "camera_zenith" => "{\"cmd\":\"set_camera_look_at\",\"az_deg\":180,\"alt_deg\":90,\"fov_deg\":90}",
            "layers_cnst" => "{\"cmd\":\"set_layer_flags\",\"constellation_lines\":true,\"constellation_bounds\":true}",
            "observer_maunakea" => "{\"cmd\":\"set_observer\",\"lat_deg\":19.8207,\"lon_deg\":-155.4681,\"alt_m\":4207.0}",
            "batch_demo" => "{\"cmd\":\"batch\",\"commands\":[{\"cmd\":\"set_projection_mode\",\"mode\":\"dome_fisheye\"},{\"cmd\":\"set_bortle_scale\",\"bortle_level\":2.0},{\"cmd\":\"set_layer_flags\",\"constellation_lines\":true,\"constellation_bounds\":true}]}",
            _ => null,
        };

        if (sample is not null)
        {
            JsonCommandTextBox.Text = sample;
        }
    }

    private void SendJsonCommandButton_Click(object sender, RoutedEventArgs e)
    {
        string cmd = JsonCommandTextBox.Text.Trim();
        _worker.Enqueue(new ExecJsonCommand(cmd, Source: "UI"));
    }

    private void ClearJsonCommandButton_Click(object sender, RoutedEventArgs e)
    {
        JsonCommandTextBox.Text = string.Empty;
        JsonResultTextBox.Text = "実行結果: 未実行";
    }

    private void LoadWarpMeshButton_Click(object sender, RoutedEventArgs e)
    {
        string path = WarpMeshPathTextBox.Text.Trim();
        _worker.Enqueue(new LoadWarpMeshCommand(path));
    }

    private void StepFrameButton_Click(object sender, RoutedEventArgs e)
    {
        _worker.Enqueue(new StepFrameCommand(1.0 / 60.0));
    }

    private void RenderProbeButton_Click(object sender, RoutedEventArgs e)
    {
        int width = Math.Max(1, (int)Math.Round(ViewportSwapChainPanel.ActualWidth));
        int height = Math.Max(1, (int)Math.Round(ViewportSwapChainPanel.ActualHeight));
        _worker.Enqueue(new RenderRgba8ProbeCommand(width, height));
    }

    private void Viewport_PointerPressed(object sender, PointerRoutedEventArgs e)
    {
        var point = e.GetCurrentPoint(ViewportSwapChainPanel);
        _lastPointerPos = point.Position;

        if (PointerModeToggle.IsChecked == true)
        {
            SendNormalizedPointer(point.Position, visible: true);
            return;
        }

        _isDragging = true;
        ViewportSwapChainPanel.CapturePointer(e.Pointer);
    }

    private void Viewport_PointerMoved(object sender, PointerRoutedEventArgs e)
    {
        var point = e.GetCurrentPoint(ViewportSwapChainPanel);
        if (PointerModeToggle.IsChecked == true && point.IsInContact)
        {
            SendNormalizedPointer(point.Position, visible: true);
            return;
        }

        if (!_isDragging)
        {
            return;
        }

        double dx = point.Position.X - _lastPointerPos.X;
        double dy = point.Position.Y - _lastPointerPos.Y;
        _lastPointerPos = point.Position;
        ApplyCamera(_cameraAzDeg - dx * 0.25, _cameraAltDeg + dy * 0.25, _cameraFovDeg);
    }

    private void Viewport_PointerReleased(object sender, PointerRoutedEventArgs e)
    {
        if (PointerModeToggle.IsChecked == true)
        {
            SendNormalizedPointer(e.GetCurrentPoint(ViewportSwapChainPanel).Position, visible: false);
            return;
        }

        if (_isDragging)
        {
            _isDragging = false;
            ViewportSwapChainPanel.ReleasePointerCapture(e.Pointer);
        }
    }

    private void Viewport_PointerWheelChanged(object sender, PointerRoutedEventArgs e)
    {
        int delta = e.GetCurrentPoint(ViewportSwapChainPanel).Properties.MouseWheelDelta;
        ApplyCamera(_cameraAzDeg, _cameraAltDeg, _cameraFovDeg - (delta > 0 ? 5.0 : -5.0));
    }

    private void SendNormalizedPointer(Point pos, bool visible)
    {
        double w = Math.Max(1.0, ViewportSwapChainPanel.ActualWidth);
        double h = Math.Max(1.0, ViewportSwapChainPanel.ActualHeight);
        double nx = Math.Clamp((pos.X / w) * 2.0 - 1.0, -1.0, 1.0);
        double ny = Math.Clamp(1.0 - (pos.Y / h) * 2.0, -1.0, 1.0);
        _worker.Enqueue(new SetPointerCommand(visible, nx, ny));
    }

    private void UpdateDateTimeDisplay()
    {
        DateTime utc = JdToDateTime(_currentJdUtc);
        DateTimeJdTextBlock.Text = $"{utc:yyyy-MM-dd HH:mm:ss} UTC\n(JD {_currentJdUtc:0.0000})";
    }

    private void UpdateCameraDisplay()
    {
        CameraReadoutTextBlock.Text =
            $"カメラ: 方位角 {_cameraAzDeg:0.0}° / 高度 {_cameraAltDeg:0.0}° / FOV {_cameraFovDeg:0.0}°";
    }

    private static double DateTimeToJd(DateTime utc)
    {
        DateTime unixEpoch = new(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc);
        return (utc - unixEpoch).TotalDays + 2440587.5;
    }

    private static DateTime JdToDateTime(double jd)
    {
        DateTime unixEpoch = new(1970, 1, 1, 0, 0, 0, DateTimeKind.Utc);
        double days = jd - 2440587.5;
        if (days < -700000.0 || days > 2900000.0 || !double.IsFinite(days))
        {
            return new DateTime(2000, 1, 1, 12, 0, 0, DateTimeKind.Utc);
        }
        return unixEpoch.AddDays(days);
    }

    private void MainWindow_Closed(object sender, WindowEventArgs args)
    {
        _remoteServer.StatusChanged -= RemoteServer_StatusChanged;
        _remoteServer.Dispose();

        _domeOutputWindow?.Close();
        _domeOutputWindow = null;

        _worker.StatusUpdated -= Worker_StatusUpdated;
        _worker.FrameRendered -= Worker_FrameRendered;
        _worker.JsonCommandExecuted -= Worker_JsonCommandExecuted;
        _worker.Dispose();
    }
}
