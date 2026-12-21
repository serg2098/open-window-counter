#include "OverlayNode.hpp"
#include "WindowAnalyzer.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <asp/fs/std.hpp>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fmt/format.h>
#include <string>

using namespace geode::prelude;

namespace {

owc::WindowAnalyzer g_analyzer;
owc::OverlayNode* g_overlay = nullptr;
bool g_exportedCurrentAttempt = false;

double resolveConfiguredTps() {
    auto preset = Mod::get()->getSettingValue<std::string>("tps-preset");
    if (preset == "60") return 60.0;
    if (preset == "120") return 120.0;
    if (preset == "240") return 240.0;
    if (preset == "360") return 360.0;
    return Mod::get()->getSettingValue<double>("custom-tps");
}

owc::AnalyzerConfig readAnalyzerConfig() {
    owc::AnalyzerConfig cfg;
    cfg.tps = resolveConfiguredTps();
    cfg.cbfMode = Mod::get()->getSettingValue<bool>("cbf-mode");
    cfg.countReleases = Mod::get()->getSettingValue<bool>("count-releases");
    return cfg;
}

owc::OverlayStyle readOverlayStyle() {
    owc::OverlayStyle style;
    style.enabled = Mod::get()->getSettingValue<bool>("enabled");
    style.cbfMode = Mod::get()->getSettingValue<bool>("cbf-mode");
    style.displayFormat = Mod::get()->getSettingValue<std::string>("display-format");
    style.windowUnit = Mod::get()->getSettingValue<std::string>("window-unit");
    style.normX = static_cast<float>(Mod::get()->getSettingValue<double>("overlay-x"));
    style.normY = static_cast<float>(Mod::get()->getSettingValue<double>("overlay-y"));
    style.scale = static_cast<float>(Mod::get()->getSettingValue<double>("overlay-scale"));
    style.opacity = static_cast<float>(Mod::get()->getSettingValue<double>("overlay-opacity"));
    style.color1f = Mod::get()->getSettingValue<ccColor3B>("color-1f");
    style.color2f = Mod::get()->getSettingValue<ccColor3B>("color-2f");
    style.color3f = Mod::get()->getSettingValue<ccColor3B>("color-3f");
    style.color4f = Mod::get()->getSettingValue<ccColor3B>("color-4f");
    style.colorWide = Mod::get()->getSettingValue<ccColor3B>("color-wide");
    return style;
}

void syncSettingsToRuntime() {
    g_analyzer.configure(readAnalyzerConfig());
    if (g_overlay) {
        g_overlay->applyStyle(readOverlayStyle());
        g_overlay->refresh(g_analyzer.summary());
    }
}

void exportCurrentAttemptIfEnabled() {
    if (g_exportedCurrentAttempt || !Mod::get()->getSettingValue<bool>("auto-export")) {
        return;
    }
    if (g_analyzer.events().empty()) {
        return;
    }
    g_exportedCurrentAttempt = true;

    auto summary = g_analyzer.summary();
    auto format = Mod::get()->getSettingValue<std::string>("export-format");
    auto saveDirRes = Mod::get()->getSaveDir();
    if (!saveDirRes) {
        log::warn("Failed to get save dir: {}", saveDirRes.unwrapErr());
        return;
    }
    auto exportDir = saveDirRes.unwrap().asStdPath() / "exports";

    auto nowEpoch = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();

    std::string baseName = fmt::format(
        "level_{}_att_{}_{}",
        summary.levelId,
        summary.attemptNumber,
        nowEpoch
    );

    if (format == "CSV" || format == "All") {
        g_analyzer.exportCsv(exportDir / (baseName + ".csv"));
    }
    if (format == "TSV" || format == "All") {
        g_analyzer.exportTsv(exportDir / (baseName + ".tsv"));
    }
    if (format == "JSON" || format == "All") {
        g_analyzer.exportJson(exportDir / (baseName + ".json"));
    }
}

} // namespace

$on_mod(Loaded) {
    g_analyzer.configure(readAnalyzerConfig());

    listenForSettingChanges<bool>("enabled", [](bool) { syncSettingsToRuntime(); });
    listenForSettingChanges<std::string>("tps-preset", [](std::string) { syncSettingsToRuntime(); });
    listenForSettingChanges<double>("custom-tps", [](double) { syncSettingsToRuntime(); });
    listenForSettingChanges<bool>("cbf-mode", [](bool) { syncSettingsToRuntime(); });
    listenForSettingChanges<bool>("count-releases", [](bool) { syncSettingsToRuntime(); });
    listenForSettingChanges<std::string>("display-format", [](std::string) { syncSettingsToRuntime(); });
    listenForSettingChanges<std::string>("window-unit", [](std::string) { syncSettingsToRuntime(); });
    listenForSettingChanges<double>("overlay-x", [](double) { syncSettingsToRuntime(); });
    listenForSettingChanges<double>("overlay-y", [](double) { syncSettingsToRuntime(); });
    listenForSettingChanges<double>("overlay-scale", [](double) { syncSettingsToRuntime(); });
    listenForSettingChanges<double>("overlay-opacity", [](double) { syncSettingsToRuntime(); });
    listenForSettingChanges<ccColor3B>("color-1f", [](ccColor3B) { syncSettingsToRuntime(); });
    listenForSettingChanges<ccColor3B>("color-2f", [](ccColor3B) { syncSettingsToRuntime(); });
    listenForSettingChanges<ccColor3B>("color-3f", [](ccColor3B) { syncSettingsToRuntime(); });
    listenForSettingChanges<ccColor3B>("color-4f", [](ccColor3B) { syncSettingsToRuntime(); });
    listenForSettingChanges<ccColor3B>("color-wide", [](ccColor3B) { syncSettingsToRuntime(); });
}

class $modify(OWCBaseGameLayer, GJBaseGameLayer) {
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (static_cast<void*>(PlayLayer::get()) == static_cast<void*>(this)) {
            double warp = m_gameState.m_timeWarp;
            g_analyzer.onPhysicsTick(dt, warp);
        }
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
        if (static_cast<void*>(PlayLayer::get()) != static_cast<void*>(this)) {
            return;
        }

        PlayerObject* target = isPlayer1 ? m_player1 : m_player2;
        double px = target ? target->getPositionX() : 0.0;
        double py = target ? target->getPositionY() : 0.0;

        g_analyzer.onInput(down, button, isPlayer1, px, py);
        if (g_overlay) {
            g_overlay->refresh(g_analyzer.summary());
        }
    }
};

class $modify(OWCPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) {
            return false;
        }

        g_analyzer.configure(readAnalyzerConfig());
        std::string name = level ? std::string(level->m_levelName) : "Unknown";
        int levelId = level ? level->m_levelID.value() : 0;
        g_analyzer.startLevel(std::move(name), levelId);
        g_exportedCurrentAttempt = false;

        g_overlay = owc::OverlayNode::create();
        if (g_overlay) {
            g_overlay->applyStyle(readOverlayStyle());
            g_overlay->refresh(g_analyzer.summary());
            this->addChild(g_overlay);
        }

        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        g_analyzer.resetAttempt(false);
        g_exportedCurrentAttempt = false;
        if (g_overlay) {
            g_overlay->refresh(g_analyzer.summary());
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        if (g_overlay) {
            g_overlay->refresh(g_analyzer.summary());
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        g_analyzer.markCompleted();
        if (g_overlay) {
            g_overlay->refresh(g_analyzer.summary());
        }
        exportCurrentAttemptIfEnabled();
    }

    void onQuit() {
        exportCurrentAttemptIfEnabled();
        g_overlay = nullptr;
        PlayLayer::onQuit();
    }
};