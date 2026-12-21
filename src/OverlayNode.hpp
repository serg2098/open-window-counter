#pragma once

#include "WindowAnalyzer.hpp"

#include <Geode/Geode.hpp>
#include <string>

namespace owc {

struct OverlayStyle {
    bool enabled = true;
    bool cbfMode = false;
    std::string displayFormat = "Full";
    std::string windowUnit = "Both";
    float normX = 0.02f;
    float normY = 0.94f;
    float scale = 0.75f;
    float opacity = 0.75f;
    cocos2d::ccColor3B color1f{254, 96, 78};
    cocos2d::ccColor3B color2f{254, 179, 73};
    cocos2d::ccColor3B color3f{253, 245, 115};
    cocos2d::ccColor3B color4f{253, 253, 253};
    cocos2d::ccColor3B colorWide{131, 235, 137};
};

class OverlayNode : public cocos2d::CCNode {
public:
    static OverlayNode* create();
    bool init() override;

    void applyStyle(const OverlayStyle& style);
    void refresh(const AttemptSummary& summary);

private:
    OverlayStyle m_style;
    cocos2d::CCLayerColor* m_backdrop = nullptr;
    cocos2d::CCLabelBMFont* m_primaryLabel = nullptr;
    cocos2d::CCLabelBMFont* m_secondaryLabel = nullptr;

    [[nodiscard]] cocos2d::ccColor3B colorForWindow(double frames) const;
    [[nodiscard]] std::string formatWindow(double frames, double ms) const;
};

} // namespace owc
