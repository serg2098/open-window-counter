using System.Globalization;
using System.Text.Json;

namespace OpenWindowCounter.LogAnalyzer;

public static class LogParsers
{
    public static (string SourceKind, IReadOnlyList<InputWindowEntry> Entries) LoadInputLog(string path, AnalyzerOptions options)
    {
        string ext = Path.GetExtension(path).ToLowerInvariant();
        if (ext == ".json")
        {
            return LoadJson(path, options);
        }
        if (ext == ".tsv")
        {
            return LoadDelimited(path, '\t', options);
        }
        if (ext == ".csv")
        {
            return LoadDelimited(path, ',', options);
        }
        throw new NotSupportedException($"Unsupported log format: {ext}");
    }

    public static IReadOnlyList<CorridorSample> LoadCorridorTsv(string path)
    {
        var samples = new List<CorridorSample>();
        using var reader = new StreamReader(path);
        string? line;
        bool headerSeen = false;

        while ((line = reader.ReadLine()) is not null)
        {
            if (string.IsNullOrWhiteSpace(line))
            {
                continue;
            }
            if (!headerSeen)
            {
                if (line.StartsWith("tick\t", StringComparison.OrdinalIgnoreCase))
                {
                    headerSeen = true;
                }
                continue;
            }

            string[] parts = line.Split('\t');
            if (parts.Length < 11)
            {
                continue;
            }

            samples.Add(new CorridorSample(
                Tick: ParseLong(parts[0]),
                Icon: (int)ParseLong(parts[1]),
                X: ParseDouble(parts[2]),
                Y: ParseDouble(parts[3]),
                UpMargin: ParseDouble(parts[4]),
                DownMargin: ParseDouble(parts[5]),
                Speed: ParseDouble(parts[6]),
                Floor: ParseDouble(parts[9]),
                Ceiling: ParseDouble(parts[10])
            ));
        }

        return samples;
    }

    private static (string, IReadOnlyList<InputWindowEntry>) LoadJson(string path, AnalyzerOptions options)
    {
        using var stream = File.OpenRead(path);
        using var doc = JsonDocument.Parse(stream);
        var root = doc.RootElement;

        var entries = new List<InputWindowEntry>();
        if (!root.TryGetProperty("inputs", out var inputsElem) || inputsElem.ValueKind != JsonValueKind.Array)
        {
            return ("json-empty", entries);
        }

        double sourceTps = root.TryGetProperty("tps", out var tpsElem) && tpsElem.TryGetDouble(out double parsedTps)
            ? parsedTps
            : options.SourceTps;

        long idx = 0;
        foreach (var item in inputsElem.EnumerateArray())
        {
            long tick = item.TryGetProperty("tick", out var t) ? t.GetInt64() : 0;
            int button = item.TryGetProperty("button", out var b) ? b.GetInt32() : 1;
            int player = item.TryGetProperty("player", out var p) ? p.GetInt32() : 1;
            bool down = !item.TryGetProperty("down", out var d) || d.GetBoolean();

            if (!down && !options.CountReleases)
            {
                continue;
            }

            double levelTime = item.TryGetProperty("level_time", out var lt) && lt.ValueKind == JsonValueKind.Number
                ? lt.GetDouble()
                : tick / sourceTps;

            double subFrame = item.TryGetProperty("subframe_offset", out var sf) && sf.ValueKind == JsonValueKind.Number
                ? sf.GetDouble()
                : 0.0;

            double x = item.TryGetProperty("x", out var xe) && xe.ValueKind == JsonValueKind.Number ? xe.GetDouble() : 0.0;
            double y = item.TryGetProperty("y", out var ye) && ye.ValueKind == JsonValueKind.Number ? ye.GetDouble() : 0.0;

            double rawFrames = 0.0;
            if (item.TryGetProperty("window_frames", out var wf) && wf.ValueKind == JsonValueKind.Number)
            {
                rawFrames = wf.GetDouble();
            }
            else if (item.TryGetProperty("raw_width", out var rw) && rw.ValueKind == JsonValueKind.Number)
            {
                rawFrames = rw.GetDouble();
            }
            else if (item.TryGetProperty("shown_width", out var sw) && sw.ValueKind == JsonValueKind.Number)
            {
                rawFrames = sw.GetDouble();
            }

            double scaledFrames = RescaleFrames(rawFrames, sourceTps, options.TargetTps, options.CbfMode);
            double ms = scaledFrames > 0.0 ? (scaledFrames / options.TargetTps) * 1000.0 : 0.0;

            entries.Add(new InputWindowEntry(
                Index: item.TryGetProperty("index", out var ix) ? ix.GetInt64() : idx,
                Tick: tick,
                Button: button,
                Player: player,
                Down: down,
                LevelTimeSec: levelTime,
                SubFrameOffset: subFrame,
                PlayerX: x,
                PlayerY: y,
                WindowFrames: scaledFrames,
                WindowMs: ms
            ));
            idx++;
        }

        string kind = root.TryGetProperty("classifier_trials", out _) ? "timing-eligibility-json" : "owc-json";
        return (kind, entries);
    }

    private static (string, IReadOnlyList<InputWindowEntry>) LoadDelimited(string path, char delimiter, AnalyzerOptions options)
    {
        var entries = new List<InputWindowEntry>();
        using var reader = new StreamReader(path);
        string? headerLine = reader.ReadLine();
        if (headerLine is null)
        {
            return ("empty", entries);
        }

        string[] headers = headerLine.Split(delimiter);
        var colMap = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        for (int i = 0; i < headers.Length; i++)
        {
            colMap[headers[i].Trim()] = i;
        }

        bool isPhysicsTrace = colMap.ContainsKey("step_dt") && !colMap.ContainsKey("window_frames");
        if (isPhysicsTrace)
        {
            return ("physics-baseline-csv", ParseBaselineTraceAsEvents(reader, delimiter, colMap, options));
        }

        string? line;
        long idx = 0;
        while ((line = reader.ReadLine()) is not null)
        {
            if (string.IsNullOrWhiteSpace(line))
            {
                continue;
            }
            string[] cols = line.Split(delimiter);
            bool down = !colMap.TryGetValue("down", out int dCol) || dCol >= cols.Length || ParseLong(cols[dCol]) != 0;
            if (!down && !options.CountReleases)
            {
                continue;
            }

            long tick = TryGetLong(cols, colMap, "tick", 0);
            int button = (int)TryGetLong(cols, colMap, "button", 1);
            int player = (int)TryGetLong(cols, colMap, "player", 1);
            double levelTime = TryGetDouble(cols, colMap, "level_time", tick / options.SourceTps);
            double subFrame = TryGetDouble(cols, colMap, "subframe_offset", 0.0);
            double x = TryGetDouble(cols, colMap, "x", 0.0);
            double y = TryGetDouble(cols, colMap, "y", 0.0);
            double rawFrames = TryGetDouble(cols, colMap, "window_frames", 0.0);

            double scaledFrames = RescaleFrames(rawFrames, options.SourceTps, options.TargetTps, options.CbfMode);
            double ms = scaledFrames > 0.0 ? (scaledFrames / options.TargetTps) * 1000.0 : 0.0;

            entries.Add(new InputWindowEntry(
                Index: TryGetLong(cols, colMap, "index", idx),
                Tick: tick,
                Button: button,
                Player: player,
                Down: down,
                LevelTimeSec: levelTime,
                SubFrameOffset: subFrame,
                PlayerX: x,
                PlayerY: y,
                WindowFrames: scaledFrames,
                WindowMs: ms
            ));
            idx++;
        }

        return (delimiter == '\t' ? "owc-tsv" : "owc-csv", entries);
    }

    private static IReadOnlyList<InputWindowEntry> ParseBaselineTraceAsEvents(
        StreamReader reader,
        char delimiter,
        Dictionary<string, int> colMap,
        AnalyzerOptions options)
    {
        var entries = new List<InputWindowEntry>();
        string? line;
        int prevRings = 0;
        long lastEventTick = 0;
        bool hasLast = false;
        long idx = 0;

        while ((line = reader.ReadLine()) is not null)
        {
            if (string.IsNullOrWhiteSpace(line))
            {
                continue;
            }
            string[] cols = line.Split(delimiter);
            long tick = TryGetLong(cols, colMap, "tick", 0);
            int rings = (int)TryGetLong(cols, colMap, "rings", 0);
            double x = TryGetDouble(cols, colMap, "x", 0.0);
            double y = TryGetDouble(cols, colMap, "y", 0.0);
            double levelTime = TryGetDouble(cols, colMap, "level_time", tick / options.SourceTps);
            double stepDt = TryGetDouble(cols, colMap, "step_dt", 1.0 / options.SourceTps);
            double inferredSourceTps = stepDt > 1e-6 ? 1.0 / stepDt : options.SourceTps;

            if (rings > prevRings)
            {
                double frames = 0.0;
                if (hasLast)
                {
                    double rawDelta = Math.Max(1.0, tick - lastEventTick);
                    frames = RescaleFrames(rawDelta, inferredSourceTps, options.TargetTps, options.CbfMode);
                }
                double ms = frames > 0.0 ? (frames / options.TargetTps) * 1000.0 : 0.0;
                entries.Add(new InputWindowEntry(idx++, tick, 1, 1, true, levelTime, 0.0, x, y, frames, ms));
                lastEventTick = tick;
                hasLast = true;
            }
            prevRings = rings;
        }

        return entries;
    }

    public static double RescaleFrames(double sourceFrames, double sourceTps, double targetTps, bool cbfMode)
    {
        if (sourceFrames <= 0.0)
        {
            return 0.0;
        }
        double scaled = sourceFrames * (targetTps / Math.Max(1.0, sourceTps));
        if (cbfMode)
        {
            return Math.Round(scaled, 3);
        }
        return Math.Max(1.0, Math.Round(scaled));
    }

    private static long TryGetLong(string[] cols, Dictionary<string, int> map, string key, long fallback) =>
        map.TryGetValue(key, out int col) && col < cols.Length ? ParseLong(cols[col]) : fallback;

    private static double TryGetDouble(string[] cols, Dictionary<string, int> map, string key, double fallback) =>
        map.TryGetValue(key, out int col) && col < cols.Length ? ParseDouble(cols[col]) : fallback;

    private static long ParseLong(string raw) =>
        long.TryParse(raw.Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out long v) ? v : 0;

    private static double ParseDouble(string raw) =>
        double.TryParse(raw.Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out double v) ? v : 0.0;
}
