using System;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading.Tasks;
using Microsoft.UI.Xaml;

namespace MitakaWinUI;

public partial class App : Application
{
    private static readonly object LogSync = new();
    private Window? _mainWindow;

    public App()
    {
        RegisterUnhandledExceptionHandlers();

        try
        {
            InitializeComponent();
        }
        catch (Exception ex)
        {
            LogUnhandledException("App.InitializeComponent", ex);
            throw;
        }
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        try
        {
            _mainWindow = new MainWindow();
            _mainWindow.Activate();
        }
        catch (Exception ex)
        {
            LogUnhandledException("App.OnLaunched", ex);
            throw;
        }
    }

    private void RegisterUnhandledExceptionHandlers()
    {
        try
        {
            this.UnhandledException += App_UnhandledException;
            AppDomain.CurrentDomain.UnhandledException += CurrentDomain_UnhandledException;
            TaskScheduler.UnobservedTaskException += TaskScheduler_UnobservedTaskException;
        }
        catch
        {
            // ハンドラ登録自体の失敗でアプリを落とさない
        }
    }

    private void App_UnhandledException(object sender, Microsoft.UI.Xaml.UnhandledExceptionEventArgs e)
    {
        LogUnhandledException("Application.UnhandledException", e.Exception, e.Message);
    }

    private static void CurrentDomain_UnhandledException(object sender, System.UnhandledExceptionEventArgs e)
    {
        string note = $"IsTerminating={e.IsTerminating}";
        if (e.ExceptionObject is Exception ex)
        {
            LogUnhandledException("AppDomain.UnhandledException", ex, note);
        }
        else
        {
            LogUnhandledException("AppDomain.UnhandledException", null, $"{note}; ExceptionObject={e.ExceptionObject}");
        }
    }

    private static void TaskScheduler_UnobservedTaskException(object? sender, UnobservedTaskExceptionEventArgs e)
    {
        LogUnhandledException("TaskScheduler.UnobservedTaskException", e.Exception);
    }

    private static void LogUnhandledException(string source, Exception? exception, string? message = null)
    {
        try
        {
            string localAppData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            if (string.IsNullOrWhiteSpace(localAppData))
            {
                localAppData = AppContext.BaseDirectory;
            }

            string logDir = Path.Combine(localAppData, "Mitaka_new", "logs");
            string logPath = Path.Combine(
                logDir,
                $"unhandled-{DateTime.Now.ToString("yyyyMMdd", CultureInfo.InvariantCulture)}.log");

            var sb = new StringBuilder();
            sb.AppendLine("========================================");
            sb.Append("Timestamp: ").AppendLine(DateTimeOffset.Now.ToString("O", CultureInfo.InvariantCulture));
            sb.Append("Source: ").AppendLine(source);
            sb.Append("ProcessId: ").AppendLine(Environment.ProcessId.ToString(CultureInfo.InvariantCulture));
            sb.Append("Runtime: ").AppendLine(RuntimeInformation.FrameworkDescription);
            sb.Append("OS: ").AppendLine(Environment.OSVersion.ToString());
            if (!string.IsNullOrWhiteSpace(message))
            {
                sb.Append("Message: ").AppendLine(message);
            }
            sb.AppendLine("Exception:");
            sb.AppendLine(exception?.ToString() ?? "(null)");
            sb.AppendLine();

            lock (LogSync)
            {
                Directory.CreateDirectory(logDir);
                File.AppendAllText(logPath, sb.ToString(), Encoding.UTF8);
            }
        }
        catch
        {
            // ログ記録自体の失敗でアプリを落とさない
        }
    }
}
