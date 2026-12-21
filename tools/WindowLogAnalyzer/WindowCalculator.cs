using System.Globalization;
using System.Text;
using System.Text.Json;

namespace OpenWindowCounter.LogAnalyzer;

public static class WindowCalculator
{
    public static AnalysisSummary Summarize(string sourceKind, IReadOnlyList<InputWindowEntry> entries, AnalyzerOptions options)
    {
        int pressCount = entries.Count(e => e.Down);
        int releaseCount = entries.Count(e => !e.Down);

        var measured = entries.Where(e => e.WindowFrames > 0.0).Select(e => e.WindowFrames).ToList();
        var measuredMs = entries.Where(e => e.WindowMs > 0.0).Select(e => e.WindowMs).ToList();

        double lastFrames = measured.Count > 0 ? measured[^1] : 0.0;
        double lastMs = measuredMs.Count > 0 ? measuredMs[^1] : 0.0;
        double minFrames = measured.Count > 0 ? measured.Min() : 0.0;
        double minMs = measuredMs.Count > 0 ? measuredMs.Min() : 0.0;
        double avgFrames = measured.Count > 0 ? measured.Average() : 0.0;
        double avgMs = measuredMs.Count > 0 ? measuredMs.Average() : 0.0;
        double medianFrames = ComputeMedian(measured);

        int f1 = 0, f2 = 0, f3 = 0, f4 = 0, f5To6 = 0, f7To8 = 0, f9Plus = 0;
        foreach (double f in measured)
        {
            if (f <= 1.5) f1++;
            else if (f <= 2.5) f2++;
            else if (f <= 3.5) f3++;
            else if (f <= 4.5) f4++;
            else if (f <= 6.5) f5To6++;
            else if (f <= 8.5) f7To8++;
            else f9Plus++;
        }

        var buckets = new WindowBuckets(f1, f2, f3, f4, f5To6, f7To8, f9Plus);
        double tightness = measured.Count == 0
            ? 0.0
            : (f1 * 4.0 + f2 * 2.5 + f3 * 1.5 + f4 * 1.0 + f5To6 * 0.5 + f7To8 * 0.25 + f9Plus * 0.1)
              / measured.Count * 2.5;

        return new AnalysisSummary(
            SourceKind: sourceKind,
            TotalEntries: entries.Count,
            PressCount: pressCount,
            ReleaseCount: releaseCount,
            TargetTps: options.TargetTps,
            CbfMode: options.CbfMode,
            LastWindowFrames: lastFrames,
            LastWindowMs: lastMs,
            MinWindowFrames: minFrames,
            MinWindowMs: minMs,
            AvgWindowFrames: avgFrames,
            AvgWindowMs: avgMs,
            MedianWindowFrames: medianFrames,
            TightnessScore: tightness,
            Buckets: buckets
        );
    }

    public static void ExportDelimited(string outputPath, IReadOnlyList<InputWindowEntry> entries, char delimiter)
    {
        string? dir = Path.GetDirectoryName(outputPath);
        if (!string.IsNullOrEmpty(dir))
        {
            Directory.CreateDirectory(dir);
        }

        var sb = new StringBuilder();
        sb.AppendLine(string.Join(delimiter, "index", "tick", "button", "player", "down", "level_time", "subframe_offset", "x", "y", "window_frames", "window_ms"));
        foreach (var e in entries)
        {
            sb.AppendLine(string.Join(
                delimiter,
                e.Index.ToString(CultureInfo.InvariantCulture),
                e.Tick.ToString(CultureInfo.InvariantCulture),
                e.Button.ToString(CultureInfo.InvariantCulture),
                e.Player.ToString(CultureInfo.InvariantCulture),
                e.Down ? "1" : "0",
                e.LevelTimeSec.ToString("F6", CultureInfo.InvariantCulture),
                e.SubFrameOffset.ToString("F6", CultureInfo.InvariantCulture),
                e.PlayerX.ToString("F4", CultureInfo.InvariantCulture),
                e.PlayerY.ToString("F4", CultureInfo.InvariantCulture),
                e.WindowFrames.ToString("F4", CultureInfo.InvariantCulture),
                e.WindowMs.ToString("F4", CultureInfo.InvariantCulture)
            ));
        }
        File.WriteAllText(outputPath, sb.ToString());
    }

    public static void ExportJson(string outputPath, AnalysisSummary summary, IReadOnlyList<InputWindowEntry> entries)
    {
        string? dir = Path.GetDirectoryName(outputPath);
        if (!string.IsNullOrEmpty(dir))
        {
            Directory.CreateDirectory(dir);
        }

        var payload = new
        {
            summary,
            inputs = entries
        };
        string json = JsonSerializer.Serialize(payload, new JsonSerializerOptions { WriteIndented = true });
        File.WriteAllText(outputPath, json);
    }

    private static double ComputeMedian(List<double> values)
    {
        if (values.Count == 0)
        {
            return 0.0;
        }
        var sorted = values.OrderBy(v => v).ToList();
        int mid = sorted.Count / 2;
        return sorted.Count % 2 == 0
            ? (sorted[mid - 1] + sorted[mid]) / 2.0
            : sorted[mid];
    }
}
