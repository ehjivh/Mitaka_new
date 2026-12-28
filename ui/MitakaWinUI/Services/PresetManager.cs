// Mitaka_new — プリセット JSON およびアプリ設定管理（SPEC_v2 Phase 3）
//
// WindowsPackageType=None（Unpackaged）でも動作し、アプリ更新で消えない
// LocalApplicationData\Mitaka_new 配下にプリセットおよび設定 JSON を保存する。

using System;
using System.Collections.Generic;
using System.IO;
using System.Text.Json;
using System.Text.Json.Serialization;
using MitakaWinUI.Interop;

namespace MitakaWinUI.Services;

internal sealed class PresetDomeConfig
{
    [JsonPropertyName("fov_deg")]
    public double FovDeg { get; set; } = 180.0;

    [JsonPropertyName("tilt_deg")]
    public double TiltDeg { get; set; } = 0.0;

    [JsonPropertyName("center_x")]
    public double CenterX { get; set; } = 0.0;

    [JsonPropertyName("center_y")]
    public double CenterY { get; set; } = 0.0;

    [JsonPropertyName("output_width")]
    public int OutputWidth { get; set; } = 1024;

    [JsonPropertyName("output_height")]
    public int OutputHeight { get; set; } = 1024;
}

internal sealed class PresetLayerFlags
{
    [JsonPropertyName("constellation_lines")]
    public bool ConstellationLines { get; set; } = true;

    [JsonPropertyName("constellation_bounds")]
    public bool ConstellationBounds { get; set; }

    [JsonPropertyName("constellation_labels")]
    public bool ConstellationLabels { get; set; } = true;

    [JsonPropertyName("constellation_art")]
    public bool ConstellationArt { get; set; }

    [JsonPropertyName("eq_grid")]
    public bool EqGrid { get; set; }

    [JsonPropertyName("az_grid")]
    public bool AzGrid { get; set; }

    [JsonPropertyName("ecliptic_line")]
    public bool EclipticLine { get; set; }

    [JsonPropertyName("atmosphere")]
    public bool Atmosphere { get; set; } = true;

    [JsonPropertyName("milky_way")]
    public bool MilkyWay { get; set; } = true;

    [JsonPropertyName("landscape")]
    public bool Landscape { get; set; } = true;
}

internal sealed class PresetObserver
{
    [JsonPropertyName("lat_deg")]
    public double LatDeg { get; set; } = 35.6725;

    [JsonPropertyName("lon_deg")]
    public double LonDeg { get; set; } = 139.54125;

    [JsonPropertyName("alt_m")]
    public double AltM { get; set; } = 58.0;
}

internal sealed class PresetCamera
{
    [JsonPropertyName("az_deg")]
    public double AzDeg { get; set; } = 180.0;

    [JsonPropertyName("alt_deg")]
    public double AltDeg { get; set; } = 30.0;

    [JsonPropertyName("fov_deg")]
    public double FovDeg { get; set; } = 60.0;
}

internal sealed class PresetPointer
{
    [JsonPropertyName("visible")]
    public bool Visible { get; set; }

    [JsonPropertyName("norm_x")]
    public double NormX { get; set; }

    [JsonPropertyName("norm_y")]
    public double NormY { get; set; }
}

internal sealed class PresetData
{
    [JsonPropertyName("schema_version")]
    public int SchemaVersion { get; set; } = 1;

    [JsonPropertyName("name")]
    public string Name { get; set; } = "default";

    [JsonPropertyName("saved_at_utc")]
    public string SavedAtUtc { get; set; } = string.Empty;

    [JsonPropertyName("projection_mode")]
    public string ProjectionMode { get; set; } = "perspective";

    [JsonPropertyName("dome_config")]
    public PresetDomeConfig DomeConfig { get; set; } = new();

    [JsonPropertyName("layer_flags")]
    public PresetLayerFlags LayerFlags { get; set; } = new();

    [JsonPropertyName("observer")]
    public PresetObserver Observer { get; set; } = new();

    [JsonPropertyName("jd_utc")]
    public double JdUtc { get; set; } = 2451545.0;

    [JsonPropertyName("bortle_scale")]
    public float BortleScale { get; set; } = 4.0f;

    [JsonPropertyName("camera")]
    public PresetCamera Camera { get; set; } = new();

    [JsonPropertyName("pointer")]
    public PresetPointer Pointer { get; set; } = new();
}

internal sealed class RemoteControlSettings
{
    [JsonPropertyName("enabled")]
    public bool Enabled { get; set; }

    [JsonPropertyName("tcp_port")]
    public int TcpPort { get; set; } = 19570;

    [JsonPropertyName("udp_port")]
    public int UdpPort { get; set; } = 19571;
}

internal sealed class PresetManager
{
    private static readonly JsonSerializerOptions PrettyOptions = new()
    {
        WriteIndented = true,
    };

    private static readonly JsonSerializerOptions CompactOptions = new()
    {
        WriteIndented = false,
    };

    public string AppDataDirectory { get; }
    public string PresetsDirectory { get; }
    public string SettingsFilePath { get; }

    public PresetManager()
    {
        string localAppData = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        if (string.IsNullOrWhiteSpace(localAppData))
        {
            localAppData = AppContext.BaseDirectory;
        }
        AppDataDirectory = Path.Combine(localAppData, "Mitaka_new");
        PresetsDirectory = Path.Combine(AppDataDirectory, "presets");
        SettingsFilePath = Path.Combine(AppDataDirectory, "settings.json");
    }

    public static string SanitizePresetName(string? rawName)
    {
        string name = (rawName ?? string.Empty).Trim();
        if (name.Length == 0)
        {
            return "default";
        }

        char[] invalidChars = Path.GetInvalidFileNameChars();
        char[] buffer = name.ToCharArray();
        for (int i = 0; i < buffer.Length; i++)
        {
            if (Array.IndexOf(invalidChars, buffer[i]) >= 0 || buffer[i] == '.' && i > 0 && buffer[i - 1] == '.')
            {
                buffer[i] = '_';
            }
        }

        string sanitized = new string(buffer).Trim(' ', '.');
        if (sanitized.Length == 0)
        {
            return "default";
        }
        if (sanitized.Length > 64)
        {
            sanitized = sanitized.Substring(0, 64);
        }
        return sanitized;
    }

    public List<string> ListPresetNames()
    {
        var names = new List<string>();
        try
        {
            if (!Directory.Exists(PresetsDirectory))
            {
                return names;
            }
            foreach (string file in Directory.GetFiles(PresetsDirectory, "*.json"))
            {
                string name = Path.GetFileNameWithoutExtension(file);
                if (!string.IsNullOrWhiteSpace(name))
                {
                    names.Add(name);
                }
            }
            names.Sort(StringComparer.OrdinalIgnoreCase);
        }
        catch
        {
            // 一覧取得失敗時は空リストを返す
        }
        return names;
    }

    public string SavePreset(string rawName, MtkStateSnapshot snapshot)
    {
        string name = SanitizePresetName(rawName);
        Directory.CreateDirectory(PresetsDirectory);

        var data = new PresetData
        {
            SchemaVersion = 1,
            Name = name,
            SavedAtUtc = DateTimeOffset.UtcNow.ToString("O"),
            ProjectionMode = snapshot.ProjectionMode switch
            {
                MtkProjectionMode.DomeFisheye => "dome_fisheye",
                MtkProjectionMode.DomeWarped => "dome_warped",
                _ => "perspective",
            },
            DomeConfig = new PresetDomeConfig
            {
                FovDeg = snapshot.DomeConfig.FovDeg,
                TiltDeg = snapshot.DomeConfig.TiltDeg,
                CenterX = snapshot.DomeConfig.CenterX,
                CenterY = snapshot.DomeConfig.CenterY,
                OutputWidth = snapshot.DomeConfig.OutputWidth,
                OutputHeight = snapshot.DomeConfig.OutputHeight,
            },
            LayerFlags = new PresetLayerFlags
            {
                ConstellationLines = snapshot.LayerFlags.ConstellationLines != 0,
                ConstellationBounds = snapshot.LayerFlags.ConstellationBounds != 0,
                ConstellationLabels = snapshot.LayerFlags.ConstellationLabels != 0,
                ConstellationArt = snapshot.LayerFlags.ConstellationArt != 0,
                EqGrid = snapshot.LayerFlags.EqGrid != 0,
                AzGrid = snapshot.LayerFlags.AzGrid != 0,
                EclipticLine = snapshot.LayerFlags.EclipticLine != 0,
                Atmosphere = snapshot.LayerFlags.Atmosphere != 0,
                MilkyWay = snapshot.LayerFlags.MilkyWay != 0,
                Landscape = snapshot.LayerFlags.Landscape != 0,
            },
            Observer = new PresetObserver
            {
                LatDeg = snapshot.ObserverLatDeg,
                LonDeg = snapshot.ObserverLonDeg,
                AltM = snapshot.ObserverAltM,
            },
            JdUtc = snapshot.JdUtc,
            BortleScale = snapshot.BortleScale,
            Camera = new PresetCamera
            {
                AzDeg = snapshot.CameraAzDeg,
                AltDeg = snapshot.CameraAltDeg,
                FovDeg = snapshot.CameraFovDeg,
            },
            Pointer = new PresetPointer
            {
                Visible = snapshot.PointerVisible != 0,
                NormX = snapshot.PointerNormX,
                NormY = snapshot.PointerNormY,
            },
        };

        string targetPath = Path.Combine(PresetsDirectory, name + ".json");
        string tempPath = targetPath + ".tmp";
        string json = JsonSerializer.Serialize(data, PrettyOptions);
        File.WriteAllText(tempPath, json);
        File.Move(tempPath, targetPath, overwrite: true);
        return targetPath;
    }

    public PresetData LoadPreset(string rawName)
    {
        string name = SanitizePresetName(rawName);
        string targetPath = Path.Combine(PresetsDirectory, name + ".json");
        if (!File.Exists(targetPath))
        {
            throw new FileNotFoundException($"プリセットが見つかりません: {name}", targetPath);
        }

        string json = File.ReadAllText(targetPath);
        PresetData? data = JsonSerializer.Deserialize<PresetData>(json);
        if (data is null)
        {
            throw new InvalidDataException($"プリセット JSON の解析に失敗しました: {name}");
        }
        return data;
    }

    public static string BuildBatchCommandJson(PresetData preset)
    {
        var commands = new object[]
        {
            new Dictionary<string, object>
            {
                ["cmd"] = "set_projection_mode",
                ["mode"] = preset.ProjectionMode,
            },
            new Dictionary<string, object>
            {
                ["cmd"] = "set_dome_config",
                ["fov_deg"] = preset.DomeConfig.FovDeg,
                ["tilt_deg"] = preset.DomeConfig.TiltDeg,
                ["center_x"] = preset.DomeConfig.CenterX,
                ["center_y"] = preset.DomeConfig.CenterY,
                ["output_width"] = preset.DomeConfig.OutputWidth,
                ["output_height"] = preset.DomeConfig.OutputHeight,
            },
            new Dictionary<string, object>
            {
                ["cmd"] = "set_layer_flags",
                ["constellation_lines"] = preset.LayerFlags.ConstellationLines,
                ["constellation_bounds"] = preset.LayerFlags.ConstellationBounds,
                ["constellation_labels"] = preset.LayerFlags.ConstellationLabels,
                ["constellation_art"] = preset.LayerFlags.ConstellationArt,
                ["eq_grid"] = preset.LayerFlags.EqGrid,
                ["az_grid"] = preset.LayerFlags.AzGrid,
                ["ecliptic_line"] = preset.LayerFlags.EclipticLine,
                ["atmosphere"] = preset.LayerFlags.Atmosphere,
                ["milky_way"] = preset.LayerFlags.MilkyWay,
                ["landscape"] = preset.LayerFlags.Landscape,
            },
            new Dictionary<string, object>
            {
                ["cmd"] = "set_observer",
                ["lat_deg"] = preset.Observer.LatDeg,
                ["lon_deg"] = preset.Observer.LonDeg,
                ["alt_m"] = preset.Observer.AltM,
            },
            new Dictionary<string, object>
            {
                ["cmd"] = "set_jd",
                ["jd_utc"] = preset.JdUtc,
            },
            new Dictionary<string, object>
            {
                ["cmd"] = "set_bortle_scale",
                ["bortle_level"] = preset.BortleScale,
            },
            new Dictionary<string, object>
            {
                ["cmd"] = "set_camera_look_at",
                ["az_deg"] = preset.Camera.AzDeg,
                ["alt_deg"] = preset.Camera.AltDeg,
                ["fov_deg"] = preset.Camera.FovDeg,
            },
            new Dictionary<string, object>
            {
                ["cmd"] = "set_pointer",
                ["visible"] = preset.Pointer.Visible,
                ["norm_x"] = preset.Pointer.NormX,
                ["norm_y"] = preset.Pointer.NormY,
            },
        };

        var batch = new Dictionary<string, object>
        {
            ["cmd"] = "batch",
            ["commands"] = commands,
        };

        return JsonSerializer.Serialize(batch, CompactOptions);
    }

    public RemoteControlSettings LoadRemoteControlSettings()
    {
        try
        {
            if (!File.Exists(SettingsFilePath))
            {
                return new RemoteControlSettings();
            }
            string json = File.ReadAllText(SettingsFilePath);
            RemoteControlSettings? settings = JsonSerializer.Deserialize<RemoteControlSettings>(json);
            if (settings is null)
            {
                return new RemoteControlSettings();
            }
            settings.TcpPort = Math.Clamp(settings.TcpPort, 1024, 65535);
            settings.UdpPort = Math.Clamp(settings.UdpPort, 1024, 65535);
            return settings;
        }
        catch
        {
            return new RemoteControlSettings();
        }
    }

    public void SaveRemoteControlSettings(RemoteControlSettings settings)
    {
        Directory.CreateDirectory(AppDataDirectory);
        string tempPath = SettingsFilePath + ".tmp";
        string json = JsonSerializer.Serialize(settings, PrettyOptions);
        File.WriteAllText(tempPath, json);
        File.Move(tempPath, SettingsFilePath, overwrite: true);
    }
}
