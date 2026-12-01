#include "ModMenu.hpp"

#include "ClipboardHelper.hpp"
#include "MacroManager.hpp"
#include "RenderManager.hpp"
#include "TpsManager.hpp"

#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <sstream>

using namespace geode::prelude;

namespace gdmod {

ModMenu* ModMenu::create() {
    auto* ret = new ModMenu();
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

void ModMenu::toggleMenu() {
    if (s_instance) {
        s_instance->onClose(nullptr);
        s_instance = nullptr;
        return;
    }

    auto* director = CCDirector::sharedDirector();
    auto* scene = director ? director->getRunningScene() : nullptr;
    if (!scene) {
        return;
    }

    auto* popup = ModMenu::create();
    if (popup) {
        s_instance = popup;
        popup->setZOrder(9999);
        scene->addChild(popup);
    }
}

bool ModMenu::isOpen() {
    return s_instance != nullptr;
}

bool ModMenu::init() {
    if (!Popup::init(440.f, 290.f, "GJ_square01.png")) {
        return false;
    }

    s_instance = this;
    this->setTitle("GD Mod Menu (F2)");

    const CCSize bgSize = m_bgSprite ? m_bgSprite->getContentSize() : CCSize{ 440.f, 290.f };

    auto* tabMenu = CCMenu::create();
    tabMenu->setPosition({ bgSize.width * 0.5f, bgSize.height - 54.f });

    struct TabDef {
        const char* title;
        int tag;
    };

    const TabDef tabs[4] = {
        { "Main/Macro", 1 },
        { "TPS/Step",   2 },
        { "Render",     3 },
        { "Tools",      4 }
    };

    float xCursor = -150.f;
    for (const auto& t : tabs) {
        auto* btnSpr = ButtonSprite::create(t.title, "bigFont.fnt", "GJ_button_01.png", 0.55f);
        auto* btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(ModMenu::onSelectTab));
        btn->setTag(t.tag);
        btn->setPosition({ xCursor, 0.f });
        tabMenu->addChild(btn);
        xCursor += 100.f;
    }

    m_mainLayer->addChild(tabMenu);

    m_contentLayer = CCLayer::create();
    m_contentLayer->setContentSize({ bgSize.width - 36.f, bgSize.height - 86.f });
    m_contentLayer->setPosition({ 18.f, 14.f });
    m_mainLayer->addChild(m_contentLayer);

    rebuildContent();
    this->scheduleUpdate();
    return true;
}

void ModMenu::onExit() {
    if (s_instance == this) {
        s_instance = nullptr;
    }
    Popup::onExit();
}

void ModMenu::onSelectTab(CCObject* sender) {
    auto* node = dynamic_cast<CCNode*>(sender);
    if (!node) {
        return;
    }

    switch (node->getTag()) {
        case 1: m_activeTab = MenuTab::MainMacro; break;
        case 2: m_activeTab = MenuTab::PhysicsTps; break;
        case 3: m_activeTab = MenuTab::Render; break;
        case 4: m_activeTab = MenuTab::Tools; break;
        default: break;
    }
    rebuildContent();
}

void ModMenu::rebuildContent() {
    if (!m_contentLayer) {
        return;
    }

    m_contentLayer->removeAllChildren();
    m_tpsInput = nullptr;
    m_pathInput = nullptr;
    m_macroStatusLabel = nullptr;
    m_macroFileLabel = nullptr;
    m_stepperInfoLabel = nullptr;
    m_renderStatusLabel = nullptr;
    m_posPreviewLabel = nullptr;

    const CCSize size = m_contentLayer->getContentSize();

    switch (m_activeTab) {
        case MenuTab::MainMacro:
            buildMainMacroTab(m_contentLayer, size);
            break;
        case MenuTab::PhysicsTps:
            buildPhysicsTpsTab(m_contentLayer, size);
            break;
        case MenuTab::Render:
            buildRenderTab(m_contentLayer, size);
            break;
        case MenuTab::Tools:
            buildToolsTab(m_contentLayer, size);
            break;
    }
}

void ModMenu::buildMainMacroTab(CCLayer* container, const CCSize& size) {
    auto& macro = MacroManager::get();
    m_availableMacroFiles = macro.listMacroFiles();

    const std::string activeFile = macro.getSelectedMacroFile();
    m_selectedMacroIndex = 0;
    for (size_t i = 0; i < m_availableMacroFiles.size(); ++i) {
        if (m_availableMacroFiles[i] == activeFile) {
            m_selectedMacroIndex = i;
            break;
        }
    }

    const char* stateStr = "Status: Idle";
    if (macro.getState() == MacroState::Recording) {
        stateStr = "Status: Recording (Pos)";
    } else if (macro.getState() == MacroState::Playing) {
        stateStr = "Status: Playing (Pos)";
    }

    m_macroStatusLabel = CCLabelBMFont::create(stateStr, "bigFont.fnt");
    m_macroStatusLabel->setScale(0.45f);
    m_macroStatusLabel->setPosition({ size.width * 0.5f, size.height - 16.f });
    container->addChild(m_macroStatusLabel);

    const std::string fileDisplay = activeFile.empty() ? "File: <new/none>" : ("File: " + activeFile);
    m_macroFileLabel = CCLabelBMFont::create(fileDisplay.c_str(), "chatFont.fnt");
    m_macroFileLabel->setScale(0.65f);
    m_macroFileLabel->setPosition({ size.width * 0.5f, size.height - 38.f });
    container->addChild(m_macroFileLabel);

    auto* menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });

    auto* recSpr = ButtonSprite::create("Record", "bigFont.fnt", "GJ_button_06.png", 0.55f);
    auto* recBtn = CCMenuItemSpriteExtra::create(recSpr, this, menu_selector(ModMenu::onRecordClicked));
    recBtn->setPosition({ size.width * 0.2f, size.height - 74.f });
    menu->addChild(recBtn);

    auto* playSpr = ButtonSprite::create("Play", "bigFont.fnt", "GJ_button_01.png", 0.55f);
    auto* playBtn = CCMenuItemSpriteExtra::create(playSpr, this, menu_selector(ModMenu::onPlayClicked));
    playBtn->setPosition({ size.width * 0.5f, size.height - 74.f });
    menu->addChild(playBtn);

    auto* stopSpr = ButtonSprite::create("Stop", "bigFont.fnt", "GJ_button_02.png", 0.55f);
    auto* stopBtn = CCMenuItemSpriteExtra::create(stopSpr, this, menu_selector(ModMenu::onStopMacroClicked));
    stopBtn->setPosition({ size.width * 0.8f, size.height - 74.f });
    menu->addChild(stopBtn);

    auto* cycleSpr = ButtonSprite::create("Select Macro File", "bigFont.fnt", "GJ_button_04.png", 0.5f);
    auto* cycleBtn = CCMenuItemSpriteExtra::create(cycleSpr, this, menu_selector(ModMenu::onCycleMacroFileClicked));
    cycleBtn->setPosition({ size.width * 0.5f, size.height - 118.f });
    menu->addChild(cycleBtn);

    container->addChild(menu);

    auto* hintLabel = CCLabelBMFont::create(
        "Records exact (x, y) per tick to separate file in /macros",
        "chatFont.fnt"
    );
    hintLabel->setScale(0.6f);
    hintLabel->setColor({ 200, 220, 255 });
    hintLabel->setPosition({ size.width * 0.5f, 22.f });
    container->addChild(hintLabel);
}

void ModMenu::buildPhysicsTpsTab(CCLayer* container, const CCSize& size) {
    auto& tpsMgr = TpsManager::get();

    auto* menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });

    const char* bypassText = tpsMgr.isTpsBypassEnabled() ? "TPS Bypass: ON" : "TPS Bypass: OFF";
    auto* bypassSpr = ButtonSprite::create(bypassText, "bigFont.fnt", "GJ_button_01.png", 0.5f);
    auto* bypassBtn = CCMenuItemSpriteExtra::create(bypassSpr, this, menu_selector(ModMenu::onToggleTpsBypass));
    bypassBtn->setPosition({ size.width * 0.25f, size.height - 18.f });
    menu->addChild(bypassBtn);

    m_tpsInput = TextInput::create(95.f, "TPS", "bigFont.fnt");
    if (m_tpsInput) {
        std::ostringstream tpsOss;
        tpsOss << std::fixed << std::setprecision(1) << tpsMgr.getTargetTps();
        m_tpsInput->setString(tpsOss.str());
        m_tpsInput->setPosition({ size.width * 0.58f, size.height - 18.f });
        container->addChild(m_tpsInput);
    }

    auto* applySpr = ButtonSprite::create("Set", "bigFont.fnt", "GJ_button_04.png", 0.5f);
    auto* applyBtn = CCMenuItemSpriteExtra::create(applySpr, this, menu_selector(ModMenu::onApplyTpsInputClicked));
    applyBtn->setPosition({ size.width * 0.85f, size.height - 18.f });
    menu->addChild(applyBtn);

    const int presets[5] = { 60, 120, 240, 360, 960 };
    float px = size.width * 0.14f;
    const float stepX = size.width * 0.18f;
    for (int p : presets) {
        auto* pSpr = ButtonSprite::create(std::to_string(p).c_str(), "bigFont.fnt", "GJ_button_01.png", 0.48f);
        auto* pBtn = CCMenuItemSpriteExtra::create(pSpr, this, menu_selector(ModMenu::onTpsPresetClicked));
        pBtn->setTag(p);
        pBtn->setPosition({ px, size.height - 56.f });
        menu->addChild(pBtn);
        px += stepX;
    }

    const char* stepperLabel = tpsMgr.isFrameStepperEnabled() ? "Frame Stepper: ON" : "Frame Stepper: OFF";
    auto* stepperSpr = ButtonSprite::create(stepperLabel, "bigFont.fnt", "GJ_button_06.png", 0.48f);
    auto* stepperBtn = CCMenuItemSpriteExtra::create(stepperSpr, this, menu_selector(ModMenu::onToggleFrameStepper));
    stepperBtn->setPosition({ size.width * 0.30f, size.height - 98.f });
    menu->addChild(stepperBtn);

    auto* stepOneSpr = ButtonSprite::create("Step (+1 Frame)", "bigFont.fnt", "GJ_button_02.png", 0.48f);
    auto* stepOneBtn = CCMenuItemSpriteExtra::create(stepOneSpr, this, menu_selector(ModMenu::onStepOneFrameClicked));
    stepOneBtn->setPosition({ size.width * 0.72f, size.height - 98.f });
    menu->addChild(stepOneBtn);

    container->addChild(menu);

    std::ostringstream infoOss;
    infoOss << std::fixed << std::setprecision(6)
            << "dt = 1.0 / TPS = " << tpsMgr.getStepDeltaSeconds()
            << "s | Tick: " << tpsMgr.getCurrentTick();
    m_stepperInfoLabel = CCLabelBMFont::create(infoOss.str().c_str(), "chatFont.fnt");
    m_stepperInfoLabel->setScale(0.62f);
    m_stepperInfoLabel->setPosition({ size.width * 0.5f, 22.f });
    container->addChild(m_stepperInfoLabel);
}

void ModMenu::buildRenderTab(CCLayer* container, const CCSize& size) {
    auto& renderMgr = RenderManager::get();

    auto* menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });

    struct QualItem {
        const char* label;
        RenderQuality q;
        int tag;
    };
    const QualItem quals[4] = {
        { "Low", RenderQuality::Low, 1 },
        { "Med", RenderQuality::Medium, 2 },
        { "High", RenderQuality::High, 3 },
        { "4K", RenderQuality::Ultra4K, 4 }
    };

    float qx = size.width * 0.16f;
    for (const auto& item : quals) {
        const char* bg = (renderMgr.getQuality() == item.q) ? "GJ_button_01.png" : "GJ_button_04.png";
        auto* spr = ButtonSprite::create(item.label, "bigFont.fnt", bg, 0.48f);
        auto* btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ModMenu::onSelectRenderQuality));
        btn->setTag(item.tag);
        btn->setPosition({ qx, size.height - 18.f });
        menu->addChild(btn);
        qx += size.width * 0.22f;
    }

    const RenderPreset preset = getRenderPreset(renderMgr.getQuality());
    std::ostringstream presetOss;
    presetOss << preset.name << " (" << preset.width << "x" << preset.height
              << ", " << preset.fps << " FPS, " << preset.bitrateMbps << " Mbps)";
    auto* presetLabel = CCLabelBMFont::create(presetOss.str().c_str(), "chatFont.fnt");
    presetLabel->setScale(0.62f);
    presetLabel->setPosition({ size.width * 0.5f, size.height - 44.f });
    container->addChild(presetLabel);

    m_pathInput = TextInput::create(240.f, "Output .mp4 path", "chatFont.fnt");
    if (m_pathInput) {
        m_pathInput->setString(renderMgr.getOutputPath().string());
        m_pathInput->setPosition({ size.width * 0.37f, size.height - 74.f });
        container->addChild(m_pathInput);
    }

    auto* changePathSpr = ButtonSprite::create("Change Path", "bigFont.fnt", "GJ_button_04.png", 0.45f);
    auto* changePathBtn = CCMenuItemSpriteExtra::create(changePathSpr, this, menu_selector(ModMenu::onChangeRenderPathClicked));
    changePathBtn->setPosition({ size.width * 0.82f, size.height - 74.f });
    menu->addChild(changePathBtn);

    const char* recLabel = renderMgr.isRendering() ? "Stop Render" : "Start Render";
    const char* recBg = renderMgr.isRendering() ? "GJ_button_02.png" : "GJ_button_06.png";
    auto* startSpr = ButtonSprite::create(recLabel, "bigFont.fnt", recBg, 0.5f);
    auto* startBtn = CCMenuItemSpriteExtra::create(startSpr, this, menu_selector(ModMenu::onToggleRenderClicked));
    startBtn->setPosition({ size.width * 0.5f, size.height - 112.f });
    menu->addChild(startBtn);

    container->addChild(menu);

    m_renderStatusLabel = CCLabelBMFont::create(renderMgr.getStatusText().c_str(), "chatFont.fnt");
    m_renderStatusLabel->setScale(0.62f);
    m_renderStatusLabel->setPosition({ size.width * 0.5f, 18.f });
    container->addChild(m_renderStatusLabel);
}

void ModMenu::buildToolsTab(CCLayer* container, const CCSize& size) {
    std::string posText = "X: 0.00000, Y: 0.00000";
    if (auto* gl = GJBaseGameLayer::get(); gl && gl->m_player1) {
        posText = ClipboardHelper::formatPosition(gl->m_player1->getPosition());
    }

    m_posPreviewLabel = CCLabelBMFont::create(posText.c_str(), "bigFont.fnt");
    m_posPreviewLabel->setScale(0.45f);
    m_posPreviewLabel->setPosition({ size.width * 0.5f, size.height - 32.f });
    container->addChild(m_posPreviewLabel);

    auto* menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });

    auto* copySpr = ButtonSprite::create("Copy Pos", "bigFont.fnt", "GJ_button_01.png", 0.55f);
    auto* copyBtn = CCMenuItemSpriteExtra::create(copySpr, this, menu_selector(ModMenu::onCopyPosClicked));
    copyBtn->setPosition({ size.width * 0.5f, size.height - 76.f });
    menu->addChild(copyBtn);

    container->addChild(menu);

    auto* noteLabel = CCLabelBMFont::create(
        "Copies 5-decimal position to system clipboard",
        "chatFont.fnt"
    );
    noteLabel->setScale(0.62f);
    noteLabel->setPosition({ size.width * 0.5f, 24.f });
    container->addChild(noteLabel);
}

void ModMenu::onRecordClicked(CCObject*) {
    MacroManager::get().startRecording();
    rebuildContent();
}

void ModMenu::onPlayClicked(CCObject*) {
    MacroManager::get().startPlaying();
    rebuildContent();
}

void ModMenu::onStopMacroClicked(CCObject*) {
    MacroManager::get().stop();
    rebuildContent();
}

void ModMenu::onCycleMacroFileClicked(CCObject*) {
    m_availableMacroFiles = MacroManager::get().listMacroFiles();
    if (m_availableMacroFiles.empty()) {
        Notification::create("No saved macro files in /macros", NotificationIcon::Info)->show();
        return;
    }

    m_selectedMacroIndex = (m_selectedMacroIndex + 1) % m_availableMacroFiles.size();
    MacroManager::get().setSelectedMacroFile(m_availableMacroFiles[m_selectedMacroIndex]);
    rebuildContent();
}

void ModMenu::onToggleTpsBypass(CCObject*) {
    auto& mgr = TpsManager::get();
    mgr.setTpsBypassEnabled(!mgr.isTpsBypassEnabled());
    rebuildContent();
}

void ModMenu::onApplyTpsInputClicked(CCObject*) {
    if (!m_tpsInput) {
        return;
    }
    const std::string str = m_tpsInput->getString();
    if (str.empty()) {
        return;
    }
    char* endPtr = nullptr;
    const double val = std::strtod(str.c_str(), &endPtr);
    if (endPtr != str.c_str()) {
        TpsManager::get().setTargetTps(val);
        rebuildContent();
    }
}

void ModMenu::onTpsPresetClicked(CCObject* sender) {
    auto* node = dynamic_cast<CCNode*>(sender);
    if (!node || node->getTag() <= 0) {
        return;
    }
    TpsManager::get().setTargetTps(static_cast<double>(node->getTag()));
    rebuildContent();
}

void ModMenu::onToggleFrameStepper(CCObject*) {
    auto& mgr = TpsManager::get();
    mgr.setFrameStepperEnabled(!mgr.isFrameStepperEnabled());
    rebuildContent();
}

void ModMenu::onStepOneFrameClicked(CCObject*) {
    if (!TpsManager::get().isFrameStepperEnabled()) {
        TpsManager::get().setFrameStepperEnabled(true);
    }
    TpsManager::get().requestStepOneFrame();
    rebuildContent();
}

void ModMenu::onSelectRenderQuality(CCObject* sender) {
    auto* node = dynamic_cast<CCNode*>(sender);
    if (!node) {
        return;
    }
    switch (node->getTag()) {
        case 1: RenderManager::get().setQuality(RenderQuality::Low); break;
        case 2: RenderManager::get().setQuality(RenderQuality::Medium); break;
        case 3: RenderManager::get().setQuality(RenderQuality::High); break;
        case 4: RenderManager::get().setQuality(RenderQuality::Ultra4K); break;
        default: break;
    }
    rebuildContent();
}

void ModMenu::onChangeRenderPathClicked(CCObject*) {
    auto& renderMgr = RenderManager::get();
    if (m_pathInput && !m_pathInput->getString().empty()) {
        renderMgr.setOutputPath(std::filesystem::path(m_pathInput->getString()));
    } else if (auto* mod = Mod::get()) {
        const auto ts = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count();
        const std::filesystem::path saveRoot(mod->getSaveDir().native());
        renderMgr.setOutputPath(saveRoot / "renders" / ("render_" + std::to_string(ts) + ".mp4"));
    }
    rebuildContent();
}

void ModMenu::onToggleRenderClicked(CCObject*) {
    auto& renderMgr = RenderManager::get();
    if (renderMgr.isRendering()) {
        renderMgr.stopRender();
    } else {
        if (m_pathInput && !m_pathInput->getString().empty()) {
            renderMgr.setOutputPath(std::filesystem::path(m_pathInput->getString()));
        }
        renderMgr.startRender();
    }
    rebuildContent();
}

void ModMenu::onCopyPosClicked(CCObject*) {
    auto* gl = GJBaseGameLayer::get();
    if (!gl || !gl->m_player1) {
        Notification::create("Player not found", NotificationIcon::Warning)->show();
        return;
    }

    const std::string formatted = ClipboardHelper::formatPosition(gl->m_player1->getPosition());
    if (ClipboardHelper::copyToSystemClipboard(formatted)) {
        Notification::create("Copied: " + formatted, NotificationIcon::Success)->show();
    } else {
        Notification::create("Clipboard copy failed", NotificationIcon::Error)->show();
    }
}

void ModMenu::update(float) {
    auto& tpsMgr = TpsManager::get();
    if (m_stepperInfoLabel) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(6)
            << "dt = 1.0 / TPS = " << tpsMgr.getStepDeltaSeconds()
            << "s | Tick: " << tpsMgr.getCurrentTick();
        m_stepperInfoLabel->setString(oss.str().c_str());
    }

    if (m_renderStatusLabel) {
        auto& renderMgr = RenderManager::get();
        std::string status = renderMgr.getStatusText();
        if (renderMgr.isRendering()) {
            status += " (" + std::to_string(renderMgr.getEncodedFrameCount()) + " frames)";
        }
        m_renderStatusLabel->setString(status.c_str());
    }

    if (m_posPreviewLabel) {
        if (auto* gl = GJBaseGameLayer::get(); gl && gl->m_player1) {
            m_posPreviewLabel->setString(
                ClipboardHelper::formatPosition(gl->m_player1->getPosition()).c_str()
            );
        }
    }
}

MobileMenuButtonLayer* MobileMenuButtonLayer::create() {
    auto* ret = new MobileMenuButtonLayer();
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool MobileMenuButtonLayer::init() {
    if (!CCLayer::init()) {
        return false;
    }

    const CCSize winSize = CCDirector::sharedDirector()->getWinSize();
    auto* menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });

    auto* spr = ButtonSprite::create("Mod", "bigFont.fnt", "GJ_button_01.png", 0.45f);
    auto* btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(MobileMenuButtonLayer::onOpenMenu));
    btn->setPosition({ winSize.width - 34.f, winSize.height - 34.f });
    menu->addChild(btn);

    this->addChild(menu);
    return true;
}

void MobileMenuButtonLayer::onOpenMenu(CCObject*) {
    ModMenu::toggleMenu();
}

} // namespace gdmod
