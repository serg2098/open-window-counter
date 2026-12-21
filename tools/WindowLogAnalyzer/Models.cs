namespace OpenWindowCounter.LogAnalyzer;

public sealed record AnalyzerOptions(
    double SourceTps = 240.0,
    double TargetTps = 240.0,
    bool CbfMode = false,
    bool CountReleases = true
);

public sealed record InputWindowEntry(
    long Index,
    long Tick,
    int Button,
    int Player,
    bool Down,
    double LevelTimeSec,
    double SubFrameOffset,
    double PlayerX,
    double PlayerY,
    double WindowFrames,
    double WindowMs
);

public sealed record CorridorSample(
    long Tick,
    int Icon,
    double X,
    double Y,
    double UpMargin,
    double DownMargin,
    double Speed,
    double Floor,
    double Ceiling
);

public sealed record WindowBuckets(
    int F1,
    int F2,
    int F3,
    int F4,
    int F5To6,
    int F7To8,
    int F9Plus
);

public sealed record AnalysisSummary(
    string SourceKind,
    int TotalEntries,
    int PressCount,
    int ReleaseCount,
    double TargetTps,
    bool CbfMode,
    double LastWindowFrames,
    double LastWindowMs,
    double MinWindowFrames,
    double MinWindowMs,
    double AvgWindowFrames,
    double AvgWindowMs,
    double MedianWindowFrames,
    double TightnessScore,
    WindowBuckets Buckets
);
