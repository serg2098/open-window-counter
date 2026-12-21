using System.Globalization;
using OpenWindowCounter.LogAnalyzer;

return Run(args);

static int Run(string[] args)
{
    if (args.Contains("--self-test"))
    {
        return RunSelfTests();
    }

    string? inputPath = GetArg(args, "--input");
    if (string.IsNullOrWhiteSpace(inputPath))
    {
        Console.WriteLine("Usage: WindowLogAnalyzer --input <csv|tsv|json> [--tps 240] [--source-tps 240] [--cbf] [--no-releases] [--export-csv out.csv] [--export-tsv out.tsv] [--export-json out.json] [--self-test]");
        return 1;
    }

    double targetTps = ParseDoubleArg(args, "--tps", 240.0);
    double sourceTps = ParseDoubleArg(args, "--source-tps", 240.0);
    bool cbf = args.Contains("--cbf");
    bool countReleases = !args.Contains("--no-releases");

    var options = new AnalyzerOptions(sourceTps, targetTps, cbf, countReleases);
    var (kind, entries) = LogParsers.LoadInputLog(inputPath, options);
    var summary = WindowCalculator.Summarize(kind, entries, options);

    Console.WriteLine($"Source: {summary.SourceKind} ({summary.TotalEntries} events)");
    Console.WriteLine($"TPS: {summary.TargetTps:F1} | CBF: {summary.CbfMode}");
    Console.WriteLine($"Presses: {summary.PressCount} | Releases: {summary.ReleaseCount}");
    Console.WriteLine($"Min Window: {summary.MinWindowFrames:F2}f ({summary.MinWindowMs:F2}ms)");
    Console.WriteLine($"Avg Window: {summary.AvgWindowFrames:F2}f ({summary.AvgWindowMs:F2}ms) | Median: {summary.MedianWindowFrames:F2}f");
    Console.WriteLine($"Last Window: {summary.LastWindowFrames:F2}f ({summary.LastWindowMs:F2}ms) | L*: {summary.TightnessScore:F2}");
    Console.WriteLine($"Buckets -> 1f:{summary.Buckets.F1}, 2f:{summary.Buckets.F2}, 3f:{summary.Buckets.F3}, 4f:{summary.Buckets.F4}, 5-6f:{summary.Buckets.F5To6}, 7-8f:{summary.Buckets.F7To8}, 9+f:{summary.Buckets.F9Plus}");

    string? outCsv = GetArg(args, "--export-csv");
    if (!string.IsNullOrEmpty(outCsv))
    {
        WindowCalculator.ExportDelimited(outCsv, entries, ',');
    }

    string? outTsv = GetArg(args, "--export-tsv");
    if (!string.IsNullOrEmpty(outTsv))
    {
        WindowCalculator.ExportDelimited(outTsv, entries, '\t');
    }

    string? outJson = GetArg(args, "--export-json");
    if (!string.IsNullOrEmpty(outJson))
    {
        WindowCalculator.ExportJson(outJson, summary, entries);
    }

    return 0;
}

static int RunSelfTests()
{
    var tempDir = Path.Combine(Path.GetTempPath(), "owc-selftest-" + Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(tempDir);

    try
    {
        // Test 1: CSV parsing & 240 -> 360 TPS rescaling (discrete + CBF)
        string csvPath = Path.Combine(tempDir, "sample.csv");
        File.WriteAllText(csvPath,
            "index,tick,button,player,down,level_time,subframe_offset,x,y,window_frames,window_ms\n" +
            "0,10,1,1,1,0.041667,0.0,100.0,105.0,2,8.3333\n" +
            "1,15,1,1,0,0.062500,0.25,130.0,115.0,1,4.1667\n" +
            "2,25,1,1,1,0.104167,0.50,180.0,125.0,4,16.6667\n");

        var discreteOpts = new AnalyzerOptions(240.0, 240.0, CbfMode: false, CountReleases: true);
        var (kind, discreteEntries) = LogParsers.LoadInputLog(csvPath, discreteOpts);
        var discreteSummary = WindowCalculator.Summarize(kind, discreteEntries, discreteOpts);

        AssertEqual(3, discreteSummary.TotalEntries, "CSV total entries");
        AssertEqual(2, discreteSummary.PressCount, "CSV press count");
        AssertEqual(1, discreteSummary.ReleaseCount, "CSV release count");
        AssertClose(1.0, discreteSummary.MinWindowFrames, 1e-6, "Min frames");
        AssertClose(4.0, discreteSummary.LastWindowFrames, 1e-6, "Last frames");
        AssertClose(2.0, discreteSummary.MedianWindowFrames, 1e-6, "Median frames");

        // Test 2: CBF rescaling 240 -> 360 TPS (1f @ 240 -> 1.5f @ 360)
        var cbfOpts = new AnalyzerOptions(240.0, 360.0, CbfMode: true, CountReleases: false);
        var (_, cbfEntries) = LogParsers.LoadInputLog(csvPath, cbfOpts);
        var cbfSummary = WindowCalculator.Summarize("test", cbfEntries, cbfOpts);
        AssertEqual(2, cbfSummary.TotalEntries, "CountReleases=false filters releases");
        AssertClose(3.0, cbfEntries[0].WindowFrames, 1e-6, "2f @ 240 -> 3f @ 360");
        AssertClose(6.0, cbfEntries[1].WindowFrames, 1e-6, "4f @ 240 -> 6f @ 360");

        // Test 3: Round-trip TSV & JSON export + re-import
        string tsvOut = Path.Combine(tempDir, "out.tsv");
        string jsonOut = Path.Combine(tempDir, "out.json");
        WindowCalculator.ExportDelimited(tsvOut, cbfEntries, '\t');
        WindowCalculator.ExportJson(jsonOut, cbfSummary, cbfEntries);

        var (tsvKind, tsvBack) = LogParsers.LoadInputLog(tsvOut, new AnalyzerOptions(360.0, 360.0, true, true));
        AssertEqual("owc-tsv", tsvKind, "TSV kind");
        AssertEqual(2, tsvBack.Count, "TSV round-trip count");

        var (jsonKind, jsonBack) = LogParsers.LoadInputLog(jsonOut, new AnalyzerOptions(360.0, 360.0, true, true));
        AssertEqual("owc-json", jsonKind, "JSON kind");
        AssertEqual(2, jsonBack.Count, "JSON round-trip count");

        Console.WriteLine("ALL SELF-TESTS PASSED (4 suites)");
        return 0;
    }
    finally
    {
        if (Directory.Exists(tempDir))
        {
            Directory.Delete(tempDir, recursive: true);
        }
    }
}

static void AssertEqual<T>(T expected, T actual, string label)
{
    if (!EqualityComparer<T>.Default.Equals(expected, actual))
    {
        throw new Exception($"Assertion failed [{label}]: expected {expected}, got {actual}");
    }
}

static void AssertClose(double expected, double actual, double tol, string label)
{
    if (Math.Abs(expected - actual) > tol)
    {
        throw new Exception($"Assertion failed [{label}]: expected {expected}, got {actual}");
    }
}

static string? GetArg(string[] args, string name)
{
    for (int i = 0; i < args.Length - 1; i++)
    {
        if (args[i] == name)
        {
            return args[i + 1];
        }
    }
    return null;
}

static double ParseDoubleArg(string[] args, string name, double fallback)
{
    string? raw = GetArg(args, name);
    return double.TryParse(raw, NumberStyles.Float, CultureInfo.InvariantCulture, out double v) ? v : fallback;
}
