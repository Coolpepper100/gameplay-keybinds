#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/UILayer.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

using namespace geode::prelude;

namespace {

bool isModEnabled() {
    return Mod::get()->getSettingValue<bool>("enabled");
}

bool shouldSuppressVanilla() {
    return isModEnabled() && Mod::get()->getSettingValue<bool>("disable-vanilla-keybinds");
}

bool hasCustomPauseBind() {
    auto binds = Mod::get()->getSettingValue<std::vector<Keybind>>("pause");
    return !binds.empty();
}

bool hasVisibleModalOverlay(CCScene* scene, CCNode* ignoreNode = nullptr) {
    if (!scene) return true;
    for (auto* child : CCArrayExt<CCNode*>(scene->getChildren())) {
        if (!child || child == ignoreNode || !child->isVisible()) continue;
        if (typeinfo_cast<FLAlertLayer*>(child)) {
            return true;
        }
    }
    return false;
}

bool isTopSceneFor(CCNode* node) {
    auto* scene = CCScene::get();
    return node && scene && node->getParent() == scene;
}

bool canProcessGameplayInput(PlayLayer* pl) {
    if (!isModEnabled() || !pl) return false;
    if (!isTopSceneFor(pl)) return false;
    if (pl->m_isPaused || pl->m_hasCompletedLevel) return false;
    return !hasVisibleModalOverlay(CCScene::get());
}

struct ButtonSlot {
    PlayerButton button;
    bool isPlayer1;
    std::vector<Keybind> heldKeys;
};

struct HeldInputTracker {
    std::array<ButtonSlot, 6> slots = {{
        {PlayerButton::Jump,  true,  {}},
        {PlayerButton::Left,  true,  {}},
        {PlayerButton::Right, true,  {}},
        {PlayerButton::Jump,  false, {}},
        {PlayerButton::Left,  false, {}},
        {PlayerButton::Right, false, {}},
    }};

    static std::size_t slotIndex(PlayerButton button, bool isPlayer1) {
        std::size_t base = isPlayer1 ? 0 : 3;
        switch (button) {
            case PlayerButton::Jump:  return base + 0;
            case PlayerButton::Left:  return base + 1;
            case PlayerButton::Right: return base + 2;
            default:                  return base + 0;
        }
    }

    void handlePlayerKeybind(
        PlayLayer* pl,
        PlayerButton button,
        bool isPlayer1,
        Keybind const& keybind,
        bool down,
        bool repeat
    ) {
        if (!isModEnabled() || !pl) return;

        // Always process key releases so held keys can never get stuck.
        if (!down) {
            for (auto& slot : slots) {
                if (slot.button != button) continue;
                auto it = std::find(slot.heldKeys.begin(), slot.heldKeys.end(), keybind);
                if (it != slot.heldKeys.end()) {
                    slot.heldKeys.erase(it);
                    if (slot.heldKeys.empty() && !pl->m_isPaused && isTopSceneFor(pl)) {
                        pl->handleButton(false, static_cast<int>(slot.button), slot.isPlayer1);
                    }
                }
            }
            return;
        }

        if (repeat || !canProcessGameplayInput(pl)) return;

        bool isTwoPlayer = pl->m_levelSettings && pl->m_levelSettings->m_twoPlayerMode;
        bool effectiveIsPlayer1 = isPlayer1;
        if (!isPlayer1 && !isTwoPlayer) {
            if (!Mod::get()->getSettingValue<bool>("p2-controls-p1-in-1p")) {
                return;
            }
            effectiveIsPlayer1 = true;
        }

        auto& slot = slots[slotIndex(button, effectiveIsPlayer1)];
        if (std::find(slot.heldKeys.begin(), slot.heldKeys.end(), keybind) == slot.heldKeys.end()) {
            slot.heldKeys.push_back(keybind);
        }

        pl->handleButton(true, static_cast<int>(button), effectiveIsPlayer1);
    }

    void releaseAll(PlayLayer* pl = nullptr) {
        for (auto& slot : slots) {
            if (!slot.heldKeys.empty()) {
                slot.heldKeys.clear();
                if (pl && !pl->m_isPaused) {
                    pl->handleButton(false, static_cast<int>(slot.button), slot.isPlayer1);
                }
            }
        }
    }
};

HeldInputTracker g_inputs;

} // namespace

class $modify(KeybindPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) {
            return false;
        }

        g_inputs.releaseAll();

        auto bindPlayerAction = [this](std::string const& settingID, PlayerButton button, bool isPlayer1) {
            this->addEventListener(
                KeybindSettingPressedEventV3(Mod::get(), settingID),
                [this, button, isPlayer1](Keybind const& keybind, bool down, bool repeat, double /*timestamp*/) {
                    g_inputs.handlePlayerKeybind(this, button, isPlayer1, keybind, down, repeat);
                }
            );
        };

        // Player 1 controls
        bindPlayerAction("p1-jump",  PlayerButton::Jump,  true);
        bindPlayerAction("p1-left",  PlayerButton::Left,  true);
        bindPlayerAction("p1-right", PlayerButton::Right, true);

        // Player 2 controls
        bindPlayerAction("p2-jump",  PlayerButton::Jump,  false);
        bindPlayerAction("p2-left",  PlayerButton::Left,  false);
        bindPlayerAction("p2-right", PlayerButton::Right, false);

        // Practice: Place Checkpoint
        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "place-checkpoint"),
            [this](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !canProcessGameplayInput(this) || !this->m_isPracticeMode) return;
                this->markCheckpoint();
            }
        );

        // Practice: Remove Checkpoint
        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "remove-checkpoint"),
            [this](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !canProcessGameplayInput(this) || !this->m_isPracticeMode) return;
                this->removeCheckpoint(false);
            }
        );

        // Practice: Toggle Practice Mode (while unpaused)
        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "toggle-practice"),
            [this](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !canProcessGameplayInput(this)) return ListenerResult::Propagate;
                this->togglePracticeMode(!this->m_isPracticeMode);
                return ListenerResult::Stop;
            }
        );

        // Restart Level (while unpaused)
        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "restart"),
            [this](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !isModEnabled() || !isTopSceneFor(this)) return ListenerResult::Propagate;
                if (this->m_isPaused || hasVisibleModalOverlay(CCScene::get())) return ListenerResult::Propagate;
                g_inputs.releaseAll(this);
                this->resetLevel();
                return ListenerResult::Stop;
            }
        );

        // Full Restart Level (while unpaused)
        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "full-restart"),
            [this](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !isModEnabled() || !isTopSceneFor(this)) return ListenerResult::Propagate;
                if (this->m_isPaused || hasVisibleModalOverlay(CCScene::get())) return ListenerResult::Propagate;
                g_inputs.releaseAll(this);
                this->fullReset();
                return ListenerResult::Stop;
            }
        );

        // Pause Level (while unpaused)
        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "pause"),
            [this](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !canProcessGameplayInput(this)) return ListenerResult::Propagate;
                g_inputs.releaseAll(this);
                this->pauseGame(false);
                return ListenerResult::Stop;
            }
        );

        return true;
    }

    void pauseGame(bool unfocused) {
        g_inputs.releaseAll();
        PlayLayer::pauseGame(unfocused);
    }

    void resetLevel() {
        g_inputs.releaseAll();
        PlayLayer::resetLevel();
    }

    void fullReset() {
        g_inputs.releaseAll();
        PlayLayer::fullReset();
    }

    void levelComplete() {
        g_inputs.releaseAll();
        PlayLayer::levelComplete();
    }

    void onQuit() {
        g_inputs.releaseAll();
        PlayLayer::onQuit();
    }
};

class $modify(KeybindUILayer, UILayer) {
    void keyDown(cocos2d::enumKeyCodes key, double timestamp) {
        auto* pl = PlayLayer::get();
        if (shouldSuppressVanilla() && pl && isTopSceneFor(pl)) {
            return;
        }
        UILayer::keyDown(key, timestamp);
    }

    void keyBackClicked() {
        auto* pl = PlayLayer::get();
        if (shouldSuppressVanilla() && pl && isTopSceneFor(pl) && hasCustomPauseBind()) {
            return;
        }
        UILayer::keyBackClicked();
    }
};

class $modify(KeybindPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto canProcessPauseInput = [this]() {
            if (!isModEnabled()) return false;
            if (!isTopSceneFor(this)) return false;
            return !hasVisibleModalOverlay(CCScene::get(), this);
        };

        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "pause"),
            [this, canProcessPauseInput](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !canProcessPauseInput()) return ListenerResult::Propagate;
                this->onResume(nullptr);
                return ListenerResult::Stop;
            }
        );

        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "restart"),
            [this, canProcessPauseInput](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !canProcessPauseInput()) return ListenerResult::Propagate;
                g_inputs.releaseAll();
                this->onRestart(nullptr);
                return ListenerResult::Stop;
            }
        );

        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "full-restart"),
            [this, canProcessPauseInput](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !canProcessPauseInput()) return ListenerResult::Propagate;
                g_inputs.releaseAll();
                this->onRestartFull(nullptr);
                return ListenerResult::Stop;
            }
        );

        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "toggle-practice"),
            [this, canProcessPauseInput](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !canProcessPauseInput()) return ListenerResult::Propagate;
                this->onPracticeMode(nullptr);
                return ListenerResult::Stop;
            }
        );
    }

    void keyDown(cocos2d::enumKeyCodes key, double timestamp) {
        if (shouldSuppressVanilla() && isTopSceneFor(this) && !hasVisibleModalOverlay(CCScene::get(), this)) {
            return;
        }
        PauseLayer::keyDown(key, timestamp);
    }

    void keyBackClicked() {
        if (shouldSuppressVanilla() && isTopSceneFor(this) && !hasVisibleModalOverlay(CCScene::get(), this) && hasCustomPauseBind()) {
            return;
        }
        PauseLayer::keyBackClicked();
    }
};
