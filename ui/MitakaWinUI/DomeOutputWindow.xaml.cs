// Mitaka_new — 全天周プロジェクター送出専用ウィンドウ（SPEC_v2 第5.2節）
//
// セカンダリディスプレイ（プロジェクター）へボーダーレス全画面で配置可能。
// UI オーバーレイを一切排除し、SwapChainPanel のみを提供する。

using System;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Windows.Graphics;
using Windows.System;

namespace MitakaWinUI;

public sealed partial class DomeOutputWindow : Window
{
    public SwapChainPanel OutputSwapChainPanel => DomeSwapChainPanel;

    public DomeOutputWindow()
    {
        InitializeComponent();
        ConfigureBorderlessFullScreen(preferSecondaryDisplay: true);
    }

    public void ConfigureBorderlessFullScreen(bool preferSecondaryDisplay)
    {
        try
        {
            AppWindow? appWindow = AppWindow;
            if (appWindow is null)
            {
                return;
            }

            if (preferSecondaryDisplay)
            {
                MoveToSecondaryDisplayIfAvailable(appWindow);
            }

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

    private static void MoveToSecondaryDisplayIfAvailable(AppWindow appWindow)
    {
        var displays = DisplayArea.FindAll();
        if (displays is null || displays.Count < 2)
        {
            return;
        }

        DisplayArea? target = null;
        for (int i = 0; i < displays.Count; i++)
        {
            if (!displays[i].IsPrimary)
            {
                target = displays[i];
                break;
            }
        }

        if (target is null)
        {
            return;
        }

        RectInt32 bounds = target.OuterBounds;
        appWindow.MoveAndResize(bounds);
    }

    private void OutputRoot_KeyDown(object sender, KeyRoutedEventArgs e)
    {
        if (e.Key == VirtualKey.Escape)
        {
            try
            {
                AppWindow?.SetPresenter(AppWindowPresenterKind.Overlapped);
            }
            catch
            {
                // 解除失敗時も閉じる処理を継続
            }
            Close();
            e.Handled = true;
        }
    }
}
