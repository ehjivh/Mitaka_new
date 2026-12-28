// Mitaka_new — 全天周プロジェクター送出専用ウィンドウ（SPEC_v2 第5.2節 / Phase 3）
//
// セカンダリ（または指定）ディスプレイへボーダーレス全画面で配置可能。
// UI オーバーレイを一切排除し、メインウィンドウと同一フレームを表示する。Esc で全画面解除して閉じる。

using System;
using System.IO;
using System.Runtime.InteropServices.WindowsRuntime;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media.Imaging;
using Windows.Graphics;
using Windows.System;

namespace MitakaWinUI;

public sealed partial class DomeOutputWindow : Window
{
    private WriteableBitmap? _domeBitmap;
    private bool _isClosed;

    public SwapChainPanel OutputSwapChainPanel => DomeSwapChainPanel;

    public DomeOutputWindow(ulong? targetDisplayIdValue = null)
    {
        InitializeComponent();
        Closed += (_, _) => _isClosed = true;
        ConfigureBorderlessFullScreen(targetDisplayIdValue);
    }

    public void ConfigureBorderlessFullScreen(ulong? targetDisplayIdValue = null)
    {
        try
        {
            AppWindow? appWindow = AppWindow;
            if (appWindow is null)
            {
                return;
            }

            MoveToTargetDisplay(appWindow, targetDisplayIdValue);

            if (appWindow.Presenter is OverlappedPresenter overlapped)
            {
                overlapped.SetBorderAndTitleBar(false, false);
            }

            appWindow.SetPresenter(AppWindowPresenterKind.FullScreen);
        }
        catch
        {
            // 実行環境によって AppWindow / DisplayArea が利用不可でも UI をクラッシュさせない
        }
    }

    public void UpdateBgraFrame(int width, int height, byte[] bgraPixels, int byteCount)
    {
        if (_isClosed || width <= 0 || height <= 0 || byteCount <= 0 || bgraPixels.Length < byteCount)
        {
            return;
        }

        if (_domeBitmap is null || _domeBitmap.PixelWidth != width || _domeBitmap.PixelHeight != height)
        {
            _domeBitmap = new WriteableBitmap(width, height);
            DomePreviewImage.Source = _domeBitmap;
        }

        using (Stream pixelStream = _domeBitmap.PixelBuffer.AsStream())
        {
            pixelStream.Position = 0;
            pixelStream.Write(bgraPixels, 0, byteCount);
        }

        _domeBitmap.Invalidate();
    }

    private static void MoveToTargetDisplay(AppWindow appWindow, ulong? targetDisplayIdValue)
    {
        var displays = DisplayArea.FindAll();
        if (displays is null || displays.Count == 0)
        {
            return;
        }

        DisplayArea? target = null;

        if (targetDisplayIdValue.HasValue)
        {
            for (int i = 0; i < displays.Count; i++)
            {
                if (displays[i].DisplayId.Value == targetDisplayIdValue.Value)
                {
                    target = displays[i];
                    break;
                }
            }
        }
        else if (displays.Count >= 2)
        {
            for (int i = 0; i < displays.Count; i++)
            {
                if (!displays[i].IsPrimary)
                {
                    target = displays[i];
                    break;
                }
            }
        }

        if (target is null)
        {
            return;
        }

        RectInt32 bounds = target.OuterBounds;
        appWindow.MoveAndResize(bounds);
    }

    private void ExitFullScreenAndClose()
    {
        if (_isClosed)
        {
            return;
        }

        try
        {
            AppWindow?.SetPresenter(AppWindowPresenterKind.Overlapped);
        }
        catch
        {
            // 解除失敗時も閉じる処理を継続
        }

        Close();
    }

    private void EscapeAccelerator_Invoked(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        ExitFullScreenAndClose();
        args.Handled = true;
    }

    private void OutputRoot_KeyDown(object sender, KeyRoutedEventArgs e)
    {
        if (e.Key == VirtualKey.Escape)
        {
            ExitFullScreenAndClose();
            e.Handled = true;
        }
    }
}
