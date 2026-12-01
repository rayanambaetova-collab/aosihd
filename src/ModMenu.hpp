#pragma once

#include "Types.hpp"
#include <Geode/Geode.hpp>
#include <string>
#include <vector>

namespace gdmod {

enum class MenuTab {
    MainMacro,
    PhysicsTps,
    Render,
    Tools
};

// В Geode v6 geode::Popup больше не шаблонный
class ModMenu : public geode::Popup {
public:
    static ModMenu* create();
    static void toggleMenu();
    static bool isOpen();

protected:
    bool init() override;
    void update(float dt) override;
    void onExit() override;

private:
    void rebuildContent() override;
    void buildMainMacroTab(cocos2d::CCLayer* container, const cocos2d::CCSize& size);
    void buildPhysicsTpsTab(cocos2d::CCLayer* container, const cocos2d::CCSize& size);
    void buildRenderTab(cocos2d::CCLayer* container, const cocos2d::CCSize& size);
    void buildToolsTab(cocos2d::CCLayer* container, const cocos2d::CCSize& size);

    void onSelectTab(cocos2d::CCObject* sender);
    void onRecordClicked(cocos2d::CCObject* sender);
    void onPlayClicked(cocos2d::CCObject* sender);
    void onStopMacroClicked(cocos2d::CCObject* sender);
    void onCycleMacroFileClicked(cocos2d::CCObject* sender);

    void onToggleTpsBypass(cocos2d::CCObject* sender);
    void onApplyTpsInputClicked(cocos2d::CCObject* sender);
    void onTpsPresetClicked(cocos2d::CCObject* sender);
    void onToggleFrameStepper(cocos2d::CCObject* sender);
    void onStepOneFrameClicked(cocos2d::CCObject* sender);

    void onSelectRenderQuality(cocos2d::CCObject* sender);
    void onChangeRenderPathClicked(cocos2d::CCObject* sender);
    void onToggleRenderClicked(cocos2d::CCObject* sender);

    void onCopyPosClicked(cocos2d::CCObject* sender);

    MenuTab m_activeTab = MenuTab::MainMacro;
    cocos2d::CCLayer* m_contentLayer = nullptr;
    geode::TextInput* m_tpsInput = nullptr;
    geode::TextInput* m_pathInput = nullptr;

    cocos2d::CCLabelBMFont* m_macroStatusLabel = nullptr;
    cocos2d::CCLabelBMFont* m_macroFileLabel = nullptr;
    cocos2d::CCLabelBMFont* m_stepperInfoLabel = nullptr;
    cocos2d::CCLabelBMFont* m_renderStatusLabel = nullptr;
    cocos2d::CCLabelBMFont* m_posPreviewLabel = nullptr;

    std::vector<std::string> m_availableMacroFiles;
    size_t m_selectedMacroIndex = 0;

    static inline ModMenu* s_instance = nullptr;
};

class MobileMenuButtonLayer : public cocos2d::CCLayer {
public:
    static MobileMenuButtonLayer* create();
    bool init() override;

private:
    void onOpenMenu(cocos2d::CCObject* sender);
};

} // namespace gdmod
