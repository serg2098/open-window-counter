#include "OverlayNode.hpp"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>

using namespace geode::prelude;

namespace owc {

OverlayNode* OverlayNode::create() {
    auto* ret = new OverlayNode();
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool OverlayNode::init() {
    if (!CCNode::init()) {
        return false;
    }

    this->setID("open-window-counter-overlay"_spr);
    this->setAnchorPoint({0.0f, 1.0f});
    this->setZOrder(100);

    m_backdrop = CCLayerColor::create({0, 0, 0, 180}, 240.0f, 52.0f);
    m_backdrop->ignoreAnchorPointForPosition(false);
    m_backdrop->setAnchorPoint({0.0f, 1.0f});
    m_backdrop->setPosition({0.0f, 0.0f});
    this->addChild(m_backdrop);

    m_primaryLabel = CCLabelBMFont::create("Win: -- | Min: --", "bigFont.fnt");
    m_primaryLabel->setAnchorPoint({0.0f, 1.0f});
    m_primaryLabel->setScale(0.42f);
    m_primaryLabel->setPosition({8.0f, -6.0f});
    this->addChild(m_primaryLabel);

    m_secondaryLabel = CCLabelBMFont::create("Avg: -- | Clicks: 0", "chatFont.fnt");
    m_secondaryLabel->setAnchorPoint({0.0f, 1.0f});
    m_secondaryLabel->setScale(0.75f);
    m_secondaryLabel->setPosition({8.0f, -28.0f});
    this->addChild(m_secondaryLabel);

    return true;
}

void OverlayNode::applyStyle(const OverlayStyle& style) {
    m_style = style;
    this->setVisible(style.enabled);
    this->setScale(style.scale);

    auto winSize = CCDirector::sharedDirector()->getWinSize();
    this->setPosition({
        winSize.width * std::clamp(style.normX, 0.0f, 1.0f),
        winSize.height * std::clamp(style.normY, 0.0f, 1.0f)
    });

    if (m_backdrop) {
        auto alpha = static_cast<GLubyte>(std::clamp(style.opacity, 0.0f, 1.0f) * 255.0f);
        m_backdrop->setOpacity(alpha);
    }

    if (m_secondaryLabel) {
        m_secondaryLabel->setVisible(style.displayFormat != "Minimal");
    }
}

std::string OverlayNode::formatWindow(double frames, double ms) const {
    if (frames <= 0.0) {
        return "--";
    }
    if (m_style.windowUnit == "Frames") {
        return m_style.cbfMode ? fmt::format("{:.2f}f", frames) : fmt::format("{}f", static_cast<int>(std::llround(frames)));
    }
    if (m_style.windowUnit == "Milliseconds") {
        return fmt::format("{:.2f}ms", ms);
    }
    if (m_style.cbfMode) {
        return fmt::format("{:.2f}f ({:.2f}ms)", frames, ms);
    }
    return fmt::format("{}f ({:.1f}ms)", static_cast<int>(std::llround(frames)), ms);
}

cocos2d::ccColor3B OverlayNode::colorForWindow(double frames) const {
    if (frames <= 0.0) {
        return {220, 220, 220};
    }
    if (frames <= 1.5) {
        return m_style.color1f;
    }
    if (frames <= 2.5) {
        return m_style.color2f;
    }
    if (frames <= 3.5) {
        return m_style.color3f;
    }
    if (frames <= 4.5) {
        return m_style.color4f;
    }
    return m_style.colorWide;
}

void OverlayNode::refresh(const AttemptSummary& summary) {
    if (!m_style.enabled) {
        return;
    }

    std::string lastStr = formatWindow(summary.lastWindowFrames, summary.lastWindowMs);
    std::string minStr = formatWindow(summary.minWindowFrames, summary.minWindowMs);
    std::string avgStr = formatWindow(summary.avgWindowFrames, summary.avgWindowMs);

    if (m_primaryLabel) {
        if (m_style.displayFormat == "Minimal") {
            m_primaryLabel->setString(fmt::format("Win: {} | #{}", lastStr, summary.pressCount).c_str());
        } else {
            m_primaryLabel->setString(fmt::format("Last: {} | Min: {}", lastStr, minStr).c_str());
        }
        m_primaryLabel->setColor(colorForWindow(summary.lastWindowFrames));
    }

    if (m_secondaryLabel && m_style.displayFormat != "Minimal") {
        std::string modeTag = summary.cbfMode
            ? fmt::format("{:.0f} TPS CBF", summary.tps)
            : fmt::format("{:.0f} TPS", summary.tps);

        if (m_style.displayFormat == "Compact") {
            m_secondaryLabel->setString(
                fmt::format("Avg: {} | C: {} | {}", avgStr, summary.pressCount, modeTag).c_str()
            );
        } else {
            m_secondaryLabel->setString(
                fmt::format(
                    "Avg: {} | Clicks: {} (R:{}) | L*: {:.2f} | {}",
                    avgStr,
                    summary.pressCount,
                    summary.releaseCount,
                    summary.tightnessScore,
                    modeTag
                ).c_str()
            );
        }
    }

    if (m_backdrop && m_primaryLabel) {
        float primaryW = m_primaryLabel->getContentSize().width * m_primaryLabel->getScaleX();
        float secondaryW = (m_secondaryLabel && m_secondaryLabel->isVisible())
            ? m_secondaryLabel->getContentSize().width * m_secondaryLabel->getScaleX()
            : 0.0f;
        float width = std::max({140.0f, primaryW + 18.0f, secondaryW + 18.0f});
        float height = (m_secondaryLabel && m_secondaryLabel->isVisible()) ? 52.0f : 30.0f;
        m_backdrop->setContentSize({width, height});
    }
}

} // namespace owc
