#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace owc {

struct AnalyzerConfig {
    double tps = 240.0;
    bool cbfMode = false;
    bool countReleases = true;
};

struct InputEventRecord {
    uint64_t index = 0;
    uint64_t tick = 0;
    int button = 1;
    bool player1 = true;
    bool down = true;
    double levelTimeSec = 0.0;
    double subFrameOffset = 0.0;
    double playerX = 0.0;
    double playerY = 0.0;
    double timeWarp = 1.0;
    double estimatedWindowFrames = 0.0;
    double estimatedWindowMs = 0.0;
};

struct WindowBuckets {
    uint64_t f1 = 0;
    uint64_t f2 = 0;
    uint64_t f3 = 0;
    uint64_t f4 = 0;
    uint64_t f5_6 = 0;
    uint64_t f7_8 = 0;
    uint64_t f9plus = 0;
};

struct AttemptSummary {
    std::string levelName;
    int levelId = 0;
    uint64_t attemptNumber = 0;
    double tps = 240.0;
    bool cbfMode = false;
    bool completed = false;
    uint64_t totalTicks = 0;
    uint64_t pressCount = 0;
    uint64_t releaseCount = 0;
    double lastWindowFrames = 0.0;
    double lastWindowMs = 0.0;
    double minWindowFrames = 0.0;
    double minWindowMs = 0.0;
    double avgWindowFrames = 0.0;
    double avgWindowMs = 0.0;
    double tightnessScore = 0.0;
    WindowBuckets buckets;
};

class WindowAnalyzer {
public:
    void configure(AnalyzerConfig config);
    [[nodiscard]] const AnalyzerConfig& config() const noexcept { return m_config; }

    void startLevel(std::string levelName, int levelId);
    void resetAttempt(bool completed = false);
    void markCompleted() noexcept { m_completed = true; }
    void onPhysicsTick(float dt, double timeWarp);
    void onInput(bool down, int button, bool player1, double playerX, double playerY);

    [[nodiscard]] AttemptSummary summary() const;
    [[nodiscard]] const std::vector<InputEventRecord>& events() const noexcept { return m_events; }

    bool exportCsv(const std::filesystem::path& filePath) const;
    bool exportTsv(const std::filesystem::path& filePath) const;
    bool exportJson(const std::filesystem::path& filePath) const;

private:
    using Clock = std::chrono::steady_clock;

    AnalyzerConfig m_config;
    std::string m_levelName = "Unknown";
    int m_levelId = 0;
    uint64_t m_attemptNumber = 1;
    bool m_completed = false;

    uint64_t m_tick = 0;
    double m_levelTimeSec = 0.0;
    double m_currentTimeWarp = 1.0;

    Clock::time_point m_lastTickTime = Clock::now();
    bool m_hasTickTime = false;

    uint64_t m_lastPressTick = 0;
    double m_lastPressTimeSec = 0.0;
    bool m_hasLastPress = false;

    uint64_t m_pressCount = 0;
    uint64_t m_releaseCount = 0;
    double m_lastWindowFrames = 0.0;
    double m_lastWindowMs = 0.0;
    double m_minWindowFrames = 0.0;
    double m_minWindowMs = 0.0;
    double m_windowFramesSum = 0.0;
    double m_windowMsSum = 0.0;
    uint64_t m_measuredCount = 0;

    WindowBuckets m_buckets;
    std::vector<InputEventRecord> m_events;

    void recordBucket(double frames);
    [[nodiscard]] double computeTightnessScore() const;
};

} // namespace owc
