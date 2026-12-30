#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/binding/GJKeybindManager.hpp>
#include <Geode/binding/UILayer.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <algorithm>
#include <cctype>
#include <set>

using namespace geode::prelude;

namespace
{
    std::set<cocos2d::enumKeyCodes> g_p1JumpKeys;
    std::set<cocos2d::enumKeyCodes> g_p2JumpKeys;

    void clearHeldJumpKeys()
    {
        g_p1JumpKeys.clear();
        g_p2JumpKeys.clear();
    }

    bool debugLoggingEnabled()
    {
        auto *mod = Mod::get();
        return mod && mod->getSettingValue<bool>("debug-logging");
    }

    bool modEnabled()
    {
        auto *mod = Mod::get();
        return mod && mod->getSettingValue<bool>("enabled");
    }

    template <typename... Args>
    void debugLog(fmt::format_string<Args...> format, Args &&...args)
    {
        if (debugLoggingEnabled())
            log::info("DoubleClickFix: {}", fmt::format(format, std::forward<Args>(args)...));
    }

    void sendGameButton(GJBaseGameLayer *layer, bool down, bool isPlayer1, char const *reason)
    {
        debugLog("game-input down={} button=1 player={} reason={}",
                 down, isPlayer1 ? 1 : 2, reason);
        layer->handleButton(down, 1, isPlayer1);
    }

    GJBaseGameLayer *activeGameplayLayer()
    {
        auto *editorLayer = LevelEditorLayer::get();
        if (editorLayer && editorLayer->m_uiLayer && editorLayer->m_uiLayer->m_editorPlaytest)
            return editorLayer;
        return PlayLayer::get();
    }

    bool compatInputMode(GJBaseGameLayer *layer)
    {
        if (!layer || layer->m_gameState.m_isDualMode)
            return false;
        return true;
    }

    bool twoPlayerMode(GJBaseGameLayer *layer)
    {
        return layer &&
               ((layer->m_levelSettings && layer->m_levelSettings->m_twoPlayerMode) ||
                (layer->m_level && layer->m_level->m_twoPlayerMode));
    }

    std::string lower(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return value;
    }

    bool actionIsJumpP1(int action)
    {
        auto name = lower(GJKeybindManager::actionToString(action));
        if (name.find("jump") != std::string::npos)
        {
            if (name.find("p2") != std::string::npos || name.find("player 2") != std::string::npos)
                return false;
            if (name.find("p1") != std::string::npos || name.find("player 1") != std::string::npos)
                return true;
        }
        return action == 1;
    }

    bool actionIsJumpP2(int action)
    {
        auto name = lower(GJKeybindManager::actionToString(action));
        if (name.find("jump") != std::string::npos &&
            (name.find("p2") != std::string::npos || name.find("player 2") != std::string::npos))
            return true;
        return action == 4;
    }

    bool keyIsJumpBind(cocos2d::enumKeyCodes key, bool &p1, bool &p2)
    {
        p1 = false;
        p2 = false;
        auto actions = GJKeybindManager::sharedState()->actionsForKey(
            key, false, false, false);
        for (int action : actions)
        {
            p1 |= actionIsJumpP1(action);
            p2 |= actionIsJumpP2(action);
        }
        return p1 || p2;
    }

    bool handlePlayerJumpKey(
        GJBaseGameLayer *layer,
        std::set<cocos2d::enumKeyCodes> &heldKeys,
        cocos2d::enumKeyCodes key,
        bool down,
        bool repeat,
        bool isPlayer1)
    {
        bool alreadyHeld = heldKeys.contains(key);
        if (repeat)
            return true;

        if (down)
        {
            if (alreadyHeld)
                return true;

            bool freshPress = !heldKeys.empty();
            heldKeys.insert(key);
            if (freshPress)
                sendGameButton(layer, false, isPlayer1, "same-player-retrigger-release");
            sendGameButton(layer, true, isPlayer1, "key-press");
            return true;
        }

        if (!alreadyHeld)
            return true;

        heldKeys.erase(key);
        if (heldKeys.empty())
            sendGameButton(layer, false, isPlayer1, "last-key-release");
        return true;
    }

    bool handleSinglePlayerJumpKey(
        GJBaseGameLayer *layer,
        cocos2d::enumKeyCodes key,
        bool down,
        bool repeat,
        bool p1,
        bool p2)
    {
        bool heldByP1 = g_p1JumpKeys.contains(key);
        bool heldByP2 = g_p2JumpKeys.contains(key);
        if (repeat)
            return true;

        if (down)
        {
            if (heldByP1 || heldByP2)
                return true;

            bool samePlayerKeyHeld =
                (p1 && !g_p1JumpKeys.empty()) || (p2 && !g_p2JumpKeys.empty());
            if (p1)
                g_p1JumpKeys.insert(key);
            if (p2)
                g_p2JumpKeys.insert(key);

            if (samePlayerKeyHeld)
                sendGameButton(layer, false, true, "same-player-retrigger-release");
            sendGameButton(layer, true, true, "key-press");
            return true;
        }

        if (!heldByP1 && !heldByP2)
            return true;

        g_p1JumpKeys.erase(key);
        g_p2JumpKeys.erase(key);
        if (g_p1JumpKeys.empty() && g_p2JumpKeys.empty())
            sendGameButton(layer, false, true, "last-key-release");
        return true;
    }

    ListenerResult handleKeyboardInput(KeyboardInputData &input)
    {
        if (!modEnabled())
        {
            g_p1JumpKeys.clear();
            g_p2JumpKeys.clear();
            return ListenerResult::Propagate;
        }

        auto *gameLayer = activeGameplayLayer();
        if (!gameLayer)
            clearHeldJumpKeys();

        bool compatibility = compatInputMode(gameLayer);
        bool isTwoPlayerMode = twoPlayerMode(gameLayer);
        bool levelTwoPlayerMode = gameLayer && gameLayer->m_level && gameLayer->m_level->m_twoPlayerMode;
        bool settingsTwoPlayerMode = gameLayer && gameLayer->m_levelSettings && gameLayer->m_levelSettings->m_twoPlayerMode;
        bool p1 = false;
        bool p2 = false;
        bool jumpBind = keyIsJumpBind(input.key, p1, p2);
        bool down = input.action != KeyboardInputData::Action::Release;
        bool repeat = input.action == KeyboardInputData::Action::Repeat;

        debugLog("physical-key key={} down={} repeat={} timestamp={} jumpBind={} p1={} p2={} compatibility={} dual={} twoPlayerMode={} levelTwoPlayerMode={} settingsTwoPlayerMode={} gameLayerPresent={} p1Keys={} p2Keys={}",
                 static_cast<int>(input.key), down, repeat, input.timestamp, jumpBind, p1, p2,
                 compatibility,
                 gameLayer ? gameLayer->m_gameState.m_isDualMode : false,
                 isTwoPlayerMode,
                 levelTwoPlayerMode,
                 settingsTwoPlayerMode,
                 gameLayer != nullptr,
                 g_p1JumpKeys.size(), g_p2JumpKeys.size());

        if (isTwoPlayerMode && jumpBind)
        {
            bool handledP1 = p1 && handlePlayerJumpKey(
                                       gameLayer, g_p1JumpKeys, input.key, down, repeat, true);
            bool handledP2 = p2 && handlePlayerJumpKey(
                                       gameLayer, g_p2JumpKeys, input.key, down, repeat, false);
            if (handledP1 || handledP2)
                return ListenerResult::Stop;
            return ListenerResult::Propagate;
        }

        if (!compatibility || !jumpBind)
            return ListenerResult::Propagate;

        if (handleSinglePlayerJumpKey(gameLayer, input.key, down, repeat, p1, p2))
            return ListenerResult::Stop;
        return ListenerResult::Propagate;
    }

}

namespace
{
    void restoreHeldJumpButtons(GJBaseGameLayer *layer)
    {
        if (!modEnabled() || !layer)
            return;

        if (twoPlayerMode(layer))
        {
            if (!g_p1JumpKeys.empty())
                sendGameButton(layer, true, true, "restore-p1-after-reset");
            if (!g_p2JumpKeys.empty())
                sendGameButton(layer, true, false, "restore-p2-after-reset");
            return;
        }

        if (!compatInputMode(layer) ||
            (g_p1JumpKeys.empty() && g_p2JumpKeys.empty()))
            return;

        sendGameButton(layer, true, true, "restore-p1-after-reset");
        debugLog("restored held jump after reset p1Keys={} p2Keys={}",
                 g_p1JumpKeys.size(), g_p2JumpKeys.size());
    }
}

$on_mod(Loaded)
{
    KeyboardInputEvent().listen(
                            [](KeyboardInputData &input)
                            {
                                return handleKeyboardInput(input);
                            },
                            -1000000)
        .leak();
}

class $modify(DoubleClickFixPlayLayer, PlayLayer)
{
    void resetLevel()
    {
        PlayLayer::resetLevel();
        restoreHeldJumpButtons(this);
    }

    bool init(GJGameLevel *level, bool useReplay)
    {
        clearHeldJumpKeys();
        bool result = PlayLayer::init(level, useReplay);
        debugLog("level loaded levelId={} levelTwoPlayerMode={} settingsTwoPlayerMode={} twoPlayerMode={} dual={} result={}",
                 level ? level->m_levelID.value() : 0,
                 level ? level->m_twoPlayerMode : false,
                 m_levelSettings ? m_levelSettings->m_twoPlayerMode : false,
                 twoPlayerMode(this),
                 m_gameState.m_isDualMode, result);
        return result;
    }
};

class $modify(DoubleClickFixLevelEditorLayer, LevelEditorLayer)
{
    void resetLevel()
    {
        LevelEditorLayer::resetLevel();
        restoreHeldJumpButtons(this);
    }

    void onPlaytest()
    {
        clearHeldJumpKeys();
        LevelEditorLayer::onPlaytest();
    }

    void onStopPlaytest()
    {
        LevelEditorLayer::onStopPlaytest();
        clearHeldJumpKeys();
    }
};