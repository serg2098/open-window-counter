#include "WindowAnalyzer.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace owc {

namespace {

std::string escapeCsv(std::string_view value) {
    bool needsQuotes = value.find_first_of(",\"\r\n") != std::string_view::npos;
    if (!needsQuotes) {
        return std::string(value);
    }
    std::string out = "\"";
    for (char ch : value) {
        if (ch == '"') {
            out += "\"\"";
        } else {
            out += ch;
        }
    }
    out += '"';
    return out;
}

std::string escapeJson(std::string_view value) {
    std::string out;
    out.reserve(value.size() + 8);
    for (char ch : value) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += ch; break;
        }
    }
    return out;
}

} // namespace

void WindowAnalyzer::configure(AnalyzerConfig config) {
    if (config.tps < 1.0) {
        config.tps = 240.0;
    }
    m_config = config;
}

void WindowAnalyzer::startLevel(std::string levelName, int levelId) {
    m_levelName = std::move(levelName);
    m_levelId = levelId;
    m_attemptNumber = 0;
    resetAttempt(false);
}

void WindowAnalyzer::resetAttempt(bool completed) {
    m_attemptNumber += 1;
    m_completed = completed;
    m_tick = 0;
    m_levelTimeSec = 0.0;
    m_currentTimeWarp = 1.0;
    m_hasTickTime = false;
    m_hasLastPress = false;
    m_lastPressTick = 0;
    m_lastPressTimeSec = 0.0;

    m_pressCount = 0;
    m_releaseCount = 0;
    m_lastWindowFrames = 0.0;
    m_lastWindowMs = 0.0;
    m_minWindowFrames = 0.0;
    m_minWindowMs = 0.0;
    m_windowFramesSum = 0.0;
    m_windowMsSum = 0.0;
    m_measuredCount = 0;
    m_buckets = WindowBuckets{};
    m_events.clear();
}

void WindowAnalyzer::onPhysicsTick(float dt, double timeWarp) {
    m_tick += 1;
    m_currentTimeWarp = (timeWarp > 0.01) ? timeWarp : 1.0;
    double effectiveDt = (dt > 0.0f) ? static_cast<double>(dt) : (1.0 / m_config.tps);
    m_levelTimeSec += effectiveDt;
    m_lastTickTime = Clock::now();
    m_hasTickTime = true;
}

void WindowAnalyzer::onInput(bool down, int button, bool player1, double playerX, double playerY) {
    if (!down && !m_config.countReleases) {
        return;
    }

    if (down) {
        m_pressCount += 1;
    } else {
        m_releaseCount += 1;
    }

    double subFrameOffset = 0.0;
    double subFrameSec = 0.0;
    if (m_config.cbfMode && m_hasTickTime) {
        auto now = Clock::now();
        double sinceTickSec = std::chrono::duration<double>(now - m_lastTickTime).count();
        double framePeriodSec = 1.0 / m_config.tps;
        subFrameSec = std::clamp(sinceTickSec, 0.0, framePeriodSec);
        subFrameOffset = subFrameSec * m_config.tps;
    }

    double exactTimeSec = m_levelTimeSec + subFrameSec;
    double windowFrames = 0.0;
    double windowMs = 0.0;

    if (m_hasLastPress) {
        double deltaSec = std::max(0.0, exactTimeSec - m_lastPressTimeSec);
        if (m_config.cbfMode) {
            windowFrames = std::max(0.05, deltaSec * m_config.tps);
            windowMs = deltaSec * 1000.0;
        } else {
            uint64_t deltaTicks = (m_tick >= m_lastPressTick) ? (m_tick - m_lastPressTick) : 0;
            double scaledTicks = static_cast<double>(std::max<uint64_t>(1, deltaTicks));
            windowFrames = scaledTicks;
            windowMs = (scaledTicks / m_config.tps) * 1000.0;
        }

        m_lastWindowFrames = windowFrames;
        m_lastWindowMs = windowMs;

        if (m_measuredCount == 0 || windowFrames < m_minWindowFrames) {
            m_minWindowFrames = windowFrames;
            m_minWindowMs = windowMs;
        }

        m_windowFramesSum += windowFrames;
        m_windowMsSum += windowMs;
        m_measuredCount += 1;
        recordBucket(windowFrames);
    }

    if (down || !m_hasLastPress) {
        m_lastPressTick = m_tick;
        m_lastPressTimeSec = exactTimeSec;
        m_hasLastPress = true;
    }

    InputEventRecord rec;
    rec.index = m_events.size();
    rec.tick = m_tick;
    rec.button = button;
    rec.player1 = player1;
    rec.down = down;
    rec.levelTimeSec = exactTimeSec;
    rec.subFrameOffset = subFrameOffset;
    rec.playerX = playerX;
    rec.playerY = playerY;
    rec.timeWarp = m_currentTimeWarp;
    rec.estimatedWindowFrames = windowFrames;
    rec.estimatedWindowMs = windowMs;
    m_events.push_back(rec);
}

void WindowAnalyzer::recordBucket(double frames) {
    if (frames <= 1.5) {
        m_buckets.f1 += 1;
    } else if (frames <= 2.5) {
        m_buckets.f2 += 1;
    } else if (frames <= 3.5) {
        m_buckets.f3 += 1;
    } else if (frames <= 4.5) {
        m_buckets.f4 += 1;
    } else if (frames <= 6.5) {
        m_buckets.f5_6 += 1;
    } else if (frames <= 8.5) {
        m_buckets.f7_8 += 1;
    } else {
        m_buckets.f9plus += 1;
    }
}

double WindowAnalyzer::computeTightnessScore() const {
    if (m_measuredCount == 0) {
        return 0.0;
    }
    // Weighted tightness index: narrow 1f-3f inputs contribute higher score
    double weighted =
        static_cast<double>(m_buckets.f1) * 4.0 +
        static_cast<double>(m_buckets.f2) * 2.5 +
        static_cast<double>(m_buckets.f3) * 1.5 +
        static_cast<double>(m_buckets.f4) * 1.0 +
        static_cast<double>(m_buckets.f5_6) * 0.5 +
        static_cast<double>(m_buckets.f7_8) * 0.25 +
        static_cast<double>(m_buckets.f9plus) * 0.1;
    return weighted / static_cast<double>(m_measuredCount) * 2.5;
}

AttemptSummary WindowAnalyzer::summary() const {
    AttemptSummary s;
    s.levelName = m_levelName;
    s.levelId = m_levelId;
    s.attemptNumber = m_attemptNumber;
    s.tps = m_config.tps;
    s.cbfMode = m_config.cbfMode;
    s.completed = m_completed;
    s.totalTicks = m_tick;
    s.pressCount = m_pressCount;
    s.releaseCount = m_releaseCount;
    s.lastWindowFrames = m_lastWindowFrames;
    s.lastWindowMs = m_lastWindowMs;
    s.minWindowFrames = m_minWindowFrames;
    s.minWindowMs = m_minWindowMs;
    if (m_measuredCount > 0) {
        s.avgWindowFrames = m_windowFramesSum / static_cast<double>(m_measuredCount);
        s.avgWindowMs = m_windowMsSum / static_cast<double>(m_measuredCount);
    }
    s.tightnessScore = computeTightnessScore();
    s.buckets = m_buckets;
    return s;
}

bool WindowAnalyzer::exportCsv(const std::filesystem::path& filePath) const {
    std::error_code ec;
    std::filesystem::create_directories(filePath.parent_path(), ec);
    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << "index,tick,button,player,down,level_time,subframe_offset,x,y,time_warp,window_frames,window_ms\n";
    out << std::fixed << std::setprecision(6);
    for (const auto& ev : m_events) {
        out << ev.index << ','
            << ev.tick << ','
            << ev.button << ','
            << (ev.player1 ? 1 : 2) << ','
            << (ev.down ? 1 : 0) << ','
            << ev.levelTimeSec << ','
            << ev.subFrameOffset << ','
            << ev.playerX << ','
            << ev.playerY << ','
            << ev.timeWarp << ','
            << ev.estimatedWindowFrames << ','
            << ev.estimatedWindowMs << '\n';
    }
    return out.good();
}

bool WindowAnalyzer::exportTsv(const std::filesystem::path& filePath) const {
    std::error_code ec;
    std::filesystem::create_directories(filePath.parent_path(), ec);
    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << "index\ttick\tbutton\tplayer\tdown\tlevel_time\tsubframe_offset\tx\ty\ttime_warp\twindow_frames\twindow_ms\n";
    out << std::fixed << std::setprecision(6);
    for (const auto& ev : m_events) {
        out << ev.index << '\t'
            << ev.tick << '\t'
            << ev.button << '\t'
            << (ev.player1 ? 1 : 2) << '\t'
            << (ev.down ? 1 : 0) << '\t'
            << ev.levelTimeSec << '\t'
            << ev.subFrameOffset << '\t'
            << ev.playerX << '\t'
            << ev.playerY << '\t'
            << ev.timeWarp << '\t'
            << ev.estimatedWindowFrames << '\t'
            << ev.estimatedWindowMs << '\n';
    }
    return out.good();
}

bool WindowAnalyzer::exportJson(const std::filesystem::path& filePath) const {
    std::error_code ec;
    std::filesystem::create_directories(filePath.parent_path(), ec);
    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    auto s = summary();
    out << std::fixed << std::setprecision(4);
    out << "{\n";
    out << "  \"level_name\": \"" << escapeJson(s.levelName) << "\",\n";
    out << "  \"level_id\": " << s.levelId << ",\n";
    out << "  \"attempt\": " << s.attemptNumber << ",\n";
    out << "  \"tps\": " << s.tps << ",\n";
    out << "  \"cbf_mode\": " << (s.cbfMode ? "true" : "false") << ",\n";
    out << "  \"completed\": " << (s.completed ? "true" : "false") << ",\n";
    out << "  \"total_ticks\": " << s.totalTicks << ",\n";
    out << "  \"press_count\": " << s.pressCount << ",\n";
    out << "  \"release_count\": " << s.releaseCount << ",\n";
    out << "  \"last_window_frames\": " << s.lastWindowFrames << ",\n";
    out << "  \"last_window_ms\": " << s.lastWindowMs << ",\n";
    out << "  \"min_window_frames\": " << s.minWindowFrames << ",\n";
    out << "  \"min_window_ms\": " << s.minWindowMs << ",\n";
    out << "  \"avg_window_frames\": " << s.avgWindowFrames << ",\n";
    out << "  \"avg_window_ms\": " << s.avgWindowMs << ",\n";
    out << "  \"tightness_score\": " << s.tightnessScore << ",\n";
    out << "  \"buckets\": {\n";
    out << "    \"1f\": " << s.buckets.f1 << ",\n";
    out << "    \"2f\": " << s.buckets.f2 << ",\n";
    out << "    \"3f\": " << s.buckets.f3 << ",\n";
    out << "    \"4f\": " << s.buckets.f4 << ",\n";
    out << "    \"5-6f\": " << s.buckets.f5_6 << ",\n";
    out << "    \"7-8f\": " << s.buckets.f7_8 << ",\n";
    out << "    \"9+f\": " << s.buckets.f9plus << "\n";
    out << "  },\n";
    out << "  \"inputs\": [\n";
    out << std::setprecision(6);
    for (size_t i = 0; i < m_events.size(); ++i) {
        const auto& ev = m_events[i];
        out << "    {"
            << "\"index\": " << ev.index
            << ", \"tick\": " << ev.tick
            << ", \"button\": " << ev.button
            << ", \"player\": " << (ev.player1 ? 1 : 2)
            << ", \"down\": " << (ev.down ? "true" : "false")
            << ", \"level_time\": " << ev.levelTimeSec
            << ", \"subframe_offset\": " << ev.subFrameOffset
            << ", \"x\": " << ev.playerX
            << ", \"y\": " << ev.playerY
            << ", \"time_warp\": " << ev.timeWarp
            << ", \"window_frames\": " << ev.estimatedWindowFrames
            << ", \"window_ms\": " << ev.estimatedWindowMs
            << "}";
        if (i + 1 < m_events.size()) {
            out << ',';
        }
        out << '\n';
    }
    out << "  ]\n";
    out << "}\n";
    return out.good();
}

} // namespace owc
