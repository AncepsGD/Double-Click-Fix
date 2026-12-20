#include <Geode/Geode.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/GJKeybindManager.hpp>
#include <algorithm>
#include <cctype>
#include <set>

using namespace geode::prelude;

namespace
{
    std::set<cocos2d::enumKeyCodes> g_p1JumpKeys;
    std::set<cocos2d::enumKeyCodes> g_p2JumpKeys;
    std::set<cocos2d::enumKeyCodes> g_physicallyHeldP2Keys;
    std::set<cocos2d::enumKeyCodes> g_vanillaP1JumpKeys;
    std::set<cocos2d::enumKeyCodes> g_suppressedP1JumpReleases;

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

    bool compatInputMode(GJBaseGameLayer *layer)
    {
        if (!layer || layer->m_gameState.m_isDualMode)
            return false;
        return true;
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

}

class $modify(DoubleClickFixKeyboard, cocos2d::CCKeyboardDispatcher)
{
    bool dispatchKeyboardMSG(cocos2d::enumKeyCodes key, bool down, bool repeat, double timestamp)
    {
        if (!modEnabled())
        {
            g_p1JumpKeys.clear();
            g_p2JumpKeys.clear();
            g_physicallyHeldP2Keys.clear();
            g_vanillaP1JumpKeys.clear();
            g_suppressedP1JumpReleases.clear();
            return cocos2d::CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
        }

        auto *playLayer = PlayLayer::get();
        bool compatibility = compatInputMode(playLayer);
        bool p1 = false;
        bool p2 = false;
        bool jumpBind = keyIsJumpBind(key, p1, p2);

        debugLog("keyboard key={} down={} repeat={} timestamp={} jumpBind={} p1={} p2={} compatibility={} dual={} p1Keys={} p2Keys={}",
                 static_cast<int>(key), down, repeat, timestamp, jumpBind, p1, p2,
                 compatibility,
                 playLayer ? playLayer->m_gameState.m_isDualMode : false,
                 g_p1JumpKeys.size(), g_p2JumpKeys.size());

        if (compatibility && jumpBind && p1 && g_suppressedP1JumpReleases.contains(key))
        {
            if (!down)
                g_suppressedP1JumpReleases.erase(key);
            return true;
        }

        if (!compatibility || !jumpBind)
            return cocos2d::CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);

        bool containsP1 = g_p1JumpKeys.contains(key);
        bool containsP2 = g_p2JumpKeys.contains(key);
        if (repeat)
        {
            if ((p1 && containsP1) || (p2 && containsP2))
                return true;
            return cocos2d::CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
        }

        if (p2)
        {
            if (down)
            {
                g_physicallyHeldP2Keys.insert(key);
                if (containsP2)
                    return true;

                if (!g_p1JumpKeys.empty() || !g_vanillaP1JumpKeys.empty())
                {
                    if (!g_p1JumpKeys.empty())
                    {
                        g_suppressedP1JumpReleases.insert(g_p1JumpKeys.begin(), g_p1JumpKeys.end());
                        g_p1JumpKeys.clear();
                        playLayer->handleButton(false, 1, true);
                    }
                    debugLog("P1+P2 vanilla key={} down=true heldP2={}",
                             static_cast<int>(key), g_physicallyHeldP2Keys.size());
                    return cocos2d::CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
                }

                bool freshP2Press = !g_p2JumpKeys.empty();
                g_p2JumpKeys.insert(key);
                if (freshP2Press)
                {
                    playLayer->handleButton(false, 1, true);
                    playLayer->handleButton(true, 1, true);
                }
                else
                {
                    playLayer->handleButton(true, 1, true);
                }
                debugLog("P2 direct jump key={} down=true p2Keys={}",
                         static_cast<int>(key), g_p2JumpKeys.size());
                return true;
            }
            else
            {
                g_physicallyHeldP2Keys.erase(key);
                if (containsP2)
                {
                    g_p2JumpKeys.erase(key);
                    if (g_p2JumpKeys.empty())
                        playLayer->handleButton(false, 1, true);
                    debugLog("P2 direct jump key={} down=false p2Keys={}",
                             static_cast<int>(key), g_p2JumpKeys.size());
                    return true;
                }
            }

            return cocos2d::CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
        }

        if (p1 && g_vanillaP1JumpKeys.contains(key))
        {
            if (!down)
                g_vanillaP1JumpKeys.erase(key);
            return cocos2d::CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
        }

        if (p1 && !g_physicallyHeldP2Keys.empty())
        {
            if (down)
                g_vanillaP1JumpKeys.insert(key);
            debugLog(
                "P1+P2 vanilla key={} down={} heldP2={}",
                static_cast<int>(key), down, g_physicallyHeldP2Keys.size());
            return cocos2d::CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
        }

        if (down && containsP1)
            return true;
        if (!down && !containsP1)
            return true;

        if (down)
        {
            if (p1)
            {
                bool freshP1Press = !g_p1JumpKeys.empty();
                g_p1JumpKeys.insert(key);
                if (freshP1Press)
                {
                    playLayer->handleButton(false, 1, true);
                    playLayer->handleButton(true, 1, true);
                }
                else
                {
                    playLayer->handleButton(true, 1, true);
                }
            }
        }
        else
        {
            if (containsP1)
            {
                g_p1JumpKeys.erase(key);
                if (g_p1JumpKeys.empty())
                    playLayer->handleButton(false, 1, true);
            }
        }

        debugLog(
            "P1 direct jump key={} down={} p1Keys={}",
            static_cast<int>(key), down,
            g_p1JumpKeys.size());
        return true;
    }
};

class $modify(DoubleClickFixPlayLayer, PlayLayer)
{
    bool init(GJGameLevel *level, bool useReplay)
    {
        g_p1JumpKeys.clear();
        g_p2JumpKeys.clear();
        g_physicallyHeldP2Keys.clear();
        g_vanillaP1JumpKeys.clear();
        g_suppressedP1JumpReleases.clear();
        bool result = PlayLayer::init(level, useReplay);
        debugLog("level loaded levelId={} twoPlayerMode={} dual={} result={}",
                 level ? level->m_levelID.value() : 0,
                 m_levelSettings ? m_levelSettings->m_twoPlayerMode : false,
                 m_gameState.m_isDualMode, result);
        return result;
    }
};