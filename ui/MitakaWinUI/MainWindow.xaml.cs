using System;
using System.IO;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media.Imaging;
using MitakaWinUI.Interop;
using MitakaWinUI.Rendering;
using Windows.Foundation;

namespace MitakaWinUI;

public sealed partial class MainWindow : Window
{
    private readonly RenderLoopWorker _worker;
    private DomeOutputWindow? _domeOutputWindow;
    private bool _isInitializingUi;
    private bool _isDragging;
    private Point _lastPointerPos;
    private RenderFrameSnapshot? _pendingFrame;
    private int _frameDispatchQueued;
    private WriteableBitmap? _previewBitmap;
    private byte[] _bgraScratch = Array.Empty<byte>();

    private double _currentJdUtc = 2451545.0; // J2000.0
    private double _cameraAzDeg = 180.0;
    private double _cameraAltDeg = 30.0;
    private double _cameraFovDeg = 60.0;

    public MainWindow()
    {
        _isInitializingUi = true;
        InitializeComponent();
        _isInitializingUi = false;

        _worker = new RenderLoopWorker(
            dataRoot: AppContext.BaseDirectory,
            astroCommonsPath: ResolveAstroCommonsPath());
        _worker.StatusUpdated += Worker_StatusUpdated;
        _worker.FrameRendered += Worker_FrameRendered;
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

        using (Stream pixelStream = _previewBitmap.PixelBuffer.AsStream())
        {
            pixelStream.Position = 0;
            pixelStream.Write(dst, 0, byteCount);
        }

        _previewBitmap.Invalidate();
        PreviewOverlayBorder.Visibility = Visibility.Collapsed;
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
                _currentJdUtc = st.JdUtc;
                _cameraAzDeg = st.CameraAzDeg;
                _cameraAltDeg = st.CameraAltDeg;
                _cameraFovDeg = st.CameraFovDeg;
                UpdateDateTimeDisplay();
                UpdateCameraDisplay();
            }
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
        if (_isInitializingUi || ProjectionModeComboBox.SelectedItem is not ComboBoxItem item)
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

    private void ApplyCurrentTimeButton_Click(object sender, RoutedEventArgs e)
    {
        _currentJdUtc = DateTimeToJd(DateTime.UtcNow);
        UpdateDateTimeDisplay();
        _worker.Enqueue(new SetJdCommand(_currentJdUtc));
    }

    private void ObserverPresetComboBox_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_isInitializingUi || ObserverPresetComboBox.SelectedItem is not ComboBoxItem item)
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
        if (_isInitializingUi)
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
        if (_isInitializingUi)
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

    private void DomeOutputButton_Click(object sender, RoutedEventArgs e)
    {
        if (_domeOutputWindow is not null)
        {
            _domeOutputWindow.Close();
            _domeOutputWindow = null;
            DomeOutputButton.Content = "ドーム出力ウィンドウを開く";
            return;
        }

        _domeOutputWindow = new DomeOutputWindow();
        _domeOutputWindow.Closed += (_, _) =>
        {
            _domeOutputWindow = null;
            DomeOutputButton.Content = "ドーム出力ウィンドウを開く";
        };
        _domeOutputWindow.Activate();
        DomeOutputButton.Content = "ドーム出力ウィンドウを閉じる";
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

    private void SendJsonCommandButton_Click(object sender, RoutedEventArgs e)
    {
        string cmd = JsonCommandTextBox.Text.Trim();
        _worker.Enqueue(new ExecJsonCommand(cmd));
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
        DateTimeJdTextBlock.Text = $"{utc:yyyy-MM-dd HH:mm:ss} UTC  (JD {_currentJdUtc:0.0000})";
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
        _domeOutputWindow?.Close();
        _domeOutputWindow = null;
        _worker.StatusUpdated -= Worker_StatusUpdated;
        _worker.FrameRendered -= Worker_FrameRendered;
        _worker.Dispose();
    }
}
