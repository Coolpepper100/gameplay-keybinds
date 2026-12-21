#include <Geode/Geode.hpp>
#include <Geode/loader/GameEvent.hpp>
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

bool hasModalOverlay(CCScene* scene, CCNode* ignoreNode = nullptr) {
    if (!scene) return true;
    for (auto* child : CCArrayExt<CCNode*>(scene->getChildren())) {
        if (!child || child == ignoreNode) continue;
        if (typeinfo_cast<FLAlertLayer*>(child)) {
            return true;
        }
    }
    return false;
}

PlayLayer* getActivePlayLayer() {
    auto* pl = PlayLayer::get();
    auto* scene = CCScene::get();
    if (!pl || !scene || pl->getParent() != scene) {
        return nullptr;
    }
    return pl;
}

PauseLayer* getActivePauseLayer() {
    auto* pl = getActivePlayLayer();
    if (!pl || !pl->m_isPaused) {
        return nullptr;
    }
    auto* scene = CCScene::get();
    auto* pauseLayer = scene->getChildByType<PauseLayer>(0);
    if (!pauseLayer) {
        return nullptr;
    }
    if (hasModalOverlay(scene, pauseLayer)) {
        return nullptr;
    }
    return pauseLayer;
}

bool canProcessGameplayInput(PlayLayer* pl) {
    if (!pl) return false;
    if (pl->m_isPaused || pl->m_hasCompletedLevel) return false;
    return !hasModalOverlay(CCScene::get());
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

    ListenerResult handlePlayerKeybind(
        PlayerButton button,
        bool isPlayer1,
        Keybind const& keybind,
        bool down,
        bool repeat
    ) {
        if (!isModEnabled()) {
            return ListenerResult::Propagate;
        }

        auto* pl = getActivePlayLayer();

        // Always process releases so keys can never get stuck if focus or pause state changes.
        if (!down) {
            bool releasedAny = false;
            for (auto& slot : slots) {
                if (slot.button != button) continue;
                auto it = std::find(slot.heldKeys.begin(), slot.heldKeys.end(), keybind);
                if (it != slot.heldKeys.end()) {
                    slot.heldKeys.erase(it);
                    releasedAny = true;
                    if (slot.heldKeys.empty() && pl && !pl->m_isPaused) {
                        pl->handleButton(false, static_cast<int>(slot.button), slot.isPlayer1);
                    }
                }
            }
            return releasedAny ? ListenerResult::Stop : ListenerResult::Propagate;
        }

        if (!canProcessGameplayInput(pl)) {
            return ListenerResult::Propagate;
        }

        if (repeat) {
            return ListenerResult::Stop;
        }

        bool isTwoPlayer = pl->m_levelSettings && pl->m_levelSettings->m_twoPlayerMode;
        bool effectiveIsPlayer1 = isPlayer1;
        if (!isPlayer1 && !isTwoPlayer) {
            if (!Mod::get()->getSettingValue<bool>("p2-controls-p1-in-1p")) {
                return ListenerResult::Propagate;
            }
            effectiveIsPlayer1 = true;
        }

        auto& slot = slots[slotIndex(button, effectiveIsPlayer1)];
        if (std::find(slot.heldKeys.begin(), slot.heldKeys.end(), keybind) == slot.heldKeys.end()) {
            slot.heldKeys.push_back(keybind);
        }

        pl->handleButton(true, static_cast<int>(button), effectiveIsPlayer1);
        return ListenerResult::Stop;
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

void registerPlayerKeybind(std::string const& settingID, PlayerButton button, bool isPlayer1) {
    listenForKeybindSettingPresses(
        settingID,
        [button, isPlayer1](Keybind const& keybind, bool down, bool repeat, double /*timestamp*/) {
            return g_inputs.handlePlayerKeybind(button, isPlayer1, keybind, down, repeat);
        }
    );
}

} // namespace

$on_game(Loaded) {
    // Player 1 controls
    registerPlayerKeybind("p1-jump",  PlayerButton::Jump,  true);
    registerPlayerKeybind("p1-left",  PlayerButton::Left,  true);
    registerPlayerKeybind("p1-right", PlayerButton::Right, true);

    // Player 2 controls
    registerPlayerKeybind("p2-jump",  PlayerButton::Jump,  false);
    registerPlayerKeybind("p2-left",  PlayerButton::Left,  false);
    registerPlayerKeybind("p2-right", PlayerButton::Right, false);

    // Practice: Place Checkpoint
    listenForKeybindSettingPresses(
        "place-checkpoint",
        [](Keybind const&, bool down, bool repeat, double) {
            if (!isModEnabled() || !down || repeat) return ListenerResult::Propagate;
            auto* pl = getActivePlayLayer();
            if (!canProcessGameplayInput(pl) || !pl->m_isPracticeMode) {
                return ListenerResult::Propagate;
            }
            pl->markCheckpoint();
            return ListenerResult::Stop;
        }
    );

    // Practice: Remove Checkpoint
    listenForKeybindSettingPresses(
        "remove-checkpoint",
        [](Keybind const&, bool down, bool repeat, double) {
            if (!isModEnabled() || !down || repeat) return ListenerResult::Propagate;
            auto* pl = getActivePlayLayer();
            if (!canProcessGameplayInput(pl) || !pl->m_isPracticeMode) {
                return ListenerResult::Propagate;
            }
            pl->removeCheckpoint(false);
            return ListenerResult::Stop;
        }
    );

    // Practice: Toggle Practice Mode
    listenForKeybindSettingPresses(
        "toggle-practice",
        [](Keybind const&, bool down, bool repeat, double) {
            if (!isModEnabled() || !down || repeat) return ListenerResult::Propagate;
            if (auto* pauseLayer = getActivePauseLayer()) {
                pauseLayer->onPracticeMode(nullptr);
                return ListenerResult::Stop;
            }
            auto* pl = getActivePlayLayer();
            if (!canProcessGameplayInput(pl)) {
                return ListenerResult::Propagate;
            }
            pl->togglePracticeMode(!pl->m_isPracticeMode);
            return ListenerResult::Stop;
        }
    );

    // Restart Level
    listenForKeybindSettingPresses(
        "restart",
        [](Keybind const&, bool down, bool repeat, double) {
            if (!isModEnabled() || !down || repeat) return ListenerResult::Propagate;
            if (auto* pauseLayer = getActivePauseLayer()) {
                g_inputs.releaseAll();
                pauseLayer->onRestart(nullptr);
                return ListenerResult::Stop;
            }
            auto* pl = getActivePlayLayer();
            if (!pl || pl->m_isPaused || hasModalOverlay(CCScene::get())) {
                return ListenerResult::Propagate;
            }
            g_inputs.releaseAll(pl);
            pl->resetLevel();
            return ListenerResult::Stop;
        }
    );

    // Full Restart Level
    listenForKeybindSettingPresses(
        "full-restart",
        [](Keybind const&, bool down, bool repeat, double) {
            if (!isModEnabled() || !down || repeat) return ListenerResult::Propagate;
            if (auto* pauseLayer = getActivePauseLayer()) {
                g_inputs.releaseAll();
                pauseLayer->onRestartFull(nullptr);
                return ListenerResult::Stop;
            }
            auto* pl = getActivePlayLayer();
            if (!pl || pl->m_isPaused || hasModalOverlay(CCScene::get())) {
                return ListenerResult::Propagate;
            }
            g_inputs.releaseAll(pl);
            pl->fullReset();
            return ListenerResult::Stop;
        }
    );

    // Pause / Resume
    listenForKeybindSettingPresses(
        "pause",
        [](Keybind const&, bool down, bool repeat, double) {
            if (!isModEnabled() || !down || repeat) return ListenerResult::Propagate;
            if (auto* pauseLayer = getActivePauseLayer()) {
                pauseLayer->onResume(nullptr);
                return ListenerResult::Stop;
            }
            auto* pl = getActivePlayLayer();
            if (!canProcessGameplayInput(pl)) {
                return ListenerResult::Propagate;
            }
            g_inputs.releaseAll(pl);
            pl->pauseGame(false);
            return ListenerResult::Stop;
        }
    );
}

class $modify(KeybindPlayLayer, PlayLayer) {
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
        if (shouldSuppressVanilla() && getActivePlayLayer()) {
            return;
        }
        UILayer::keyDown(key, timestamp);
    }

    void keyUp(cocos2d::enumKeyCodes key, double timestamp) {
        if (shouldSuppressVanilla() && getActivePlayLayer()) {
            return;
        }
        UILayer::keyUp(key, timestamp);
    }

    void keyBackClicked() {
        if (shouldSuppressVanilla() && getActivePlayLayer() && hasCustomPauseBind()) {
            return;
        }
        UILayer::keyBackClicked();
    }
};

class $modify(KeybindPauseLayer, PauseLayer) {
    void keyDown(cocos2d::enumKeyCodes key, double timestamp) {
        if (shouldSuppressVanilla() && getActivePauseLayer() == this) {
            return;
        }
        PauseLayer::keyDown(key, timestamp);
    }

    void keyBackClicked() {
        if (shouldSuppressVanilla() && getActivePauseLayer() == this && hasCustomPauseBind()) {
            return;
        }
        PauseLayer::keyBackClicked();
    }
};
