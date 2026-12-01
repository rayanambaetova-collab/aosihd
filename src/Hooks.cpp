#include "MacroManager.hpp"
#include "ModMenu.hpp"
#include "RenderManager.hpp"
#include "TpsManager.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

$on_mod(Loaded) {
    gdmod::TpsManager::get().loadSettings();
    gdmod::RenderManager::get().loadSettings();
}

struct KeyboardHook : Modify<KeyboardHook, CCKeyboardDispatcher> {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool isRepeat) {
        if (down && !isRepeat && key == cocos2d::KEY_F2) {
            gdmod::ModMenu::toggleMenu();
            return true;
        }
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, isRepeat);
    }
};

struct GameLayerHook : Modify<GameLayerHook, GJBaseGameLayer> {
    void update(float dt) {
        static thread_local bool s_inUpdateGuard = false;
        if (s_inUpdateGuard) {
            GJBaseGameLayer::update(dt);
            return;
        }

        auto& tpsMgr = gdmod::TpsManager::get();
        auto& macroMgr = gdmod::MacroManager::get();
        auto& renderMgr = gdmod::RenderManager::get();

        double stepDt = 0.0;
        const uint32_t steps = tpsMgr.consumeSimulationSteps(dt, stepDt);

        s_inUpdateGuard = true;
        for (uint32_t i = 0; i < steps; ++i) {
            GJBaseGameLayer::update(static_cast<float>(stepDt));
            macroMgr.onSimulationTick(this, tpsMgr.getCurrentTick());
        }
        s_inUpdateGuard = false;

        renderMgr.captureCurrentFrameIfRendering();
    }
};

struct PlayLayerHook : Modify<PlayLayerHook, PlayLayer> {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) {
            return false;
        }

        if (auto* mobileBtn = gdmod::MobileMenuButtonLayer::create()) {
            mobileBtn->setZOrder(50);
            this->addChild(mobileBtn);
        }

        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        gdmod::MacroManager::get().onAttemptReset(this);
    }
};

struct PauseLayerHook : Modify<PauseLayerHook, PauseLayer> {
    void customSetup() {
        PauseLayer::customSetup();

        const CCSize winSize = CCDirector::sharedDirector()->getWinSize();
        auto* menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });

        auto* spr = ButtonSprite::create("Mod Menu", "bigFont.fnt", "GJ_button_01.png", 0.5f);
        auto* btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(PauseLayerHook::onOpenModMenu));
        btn->setPosition({ winSize.width - 75.f, 45.f });
        menu->addChild(btn);

        this->addChild(menu);
    }

    void onOpenModMenu(CCObject*) {
        gdmod::ModMenu::toggleMenu();
    }
};
