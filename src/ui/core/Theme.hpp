#pragma once

#include <Geode/cocos/include/cocos2d.h>
#include <Geode/loader/Mod.hpp>
#include <algorithm>
#include <vector>

namespace lazer {

// osu!'s OverlayColourProvider (Purple scheme, hue 255): colours are HSL
// with fixed saturation / lightness per role.
namespace theme {
    constexpr cocos2d::ccColor4B BACKGROUND4 {48, 46, 56, 255};   // (0.1, 0.20)
    constexpr cocos2d::ccColor4B BACKGROUND5 {36, 34, 42, 255};   // (0.1, 0.15)
    constexpr cocos2d::ccColor4B BACKGROUND6 {24, 23, 28, 255};   // (0.1, 0.10)
    constexpr cocos2d::ccColor4B DARK3 {57, 51, 77, 255};         // (0.2, 0.25)
    constexpr cocos2d::ccColor4B COLOUR3 {89, 51, 204, 255};      // (0.6, 0.50)
    constexpr cocos2d::ccColor4B HIGHLIGHT1 {140, 102, 255, 255}; // (1.0, 0.70)
    constexpr cocos2d::ccColor3B CONTENT1 {255, 255, 255};        // (0.4, 1.00)
    constexpr cocos2d::ccColor3B CONTENT2 {224, 219, 240};        // (0.4, 0.90)
    constexpr cocos2d::ccColor3B LIGHT1 {194, 184, 224};          // (0.4, 0.80)
    constexpr cocos2d::ccColor3B FOREGROUND1 {148, 143, 163};     // (0.1, 0.60)
    constexpr cocos2d::ccColor4B BACKGROUND1 {97, 92, 112, 255};  // (0.1, 0.40)
    constexpr cocos2d::ccColor4B BACKGROUND2 {73, 69, 84, 255};   // (0.1, 0.30)
    constexpr cocos2d::ccColor4B BACKGROUND3 {61, 57, 70, 255};   // (0.1, 0.25)
    constexpr cocos2d::ccColor4B DARK2 {69, 61, 92, 255};         // (0.2, 0.30)
    constexpr cocos2d::ccColor4B DARK4 {46, 41, 61, 255};         // (0.2, 0.20)
    constexpr cocos2d::ccColor4B LIGHT3 {163, 148, 209, 255};     // (0.4, 0.70)
    constexpr cocos2d::ccColor4B LIGHT4 {102, 77, 178, 255};      // (0.4, 0.50)
    // Colour4.Darken(x) divides by 1 + x.
    constexpr cocos2d::ccColor4B BACKGROUND4_DARK {44, 42, 51, 255}; // Background4.Darken(0.1): form controls
    constexpr cocos2d::ccColor4B HIGHLIGHT1_DARK {127, 93, 232, 255}; // Highlight1.Darken(0.1)
    // OsuColour.Orange1 / Red1 / Pink3 (SettingsNote warning / critical, DangerousButtonColour).
    constexpr cocos2d::ccColor4B ORANGE1 {255, 217, 102, 255};
    constexpr cocos2d::ccColor4B RED1 {255, 102, 102, 255};
    constexpr cocos2d::ccColor4B PINK3 {204, 51, 120, 255};

    inline cocos2d::ccColor3B rgb(cocos2d::ccColor4B c) { return {c.r, c.g, c.b}; }

    // HSL -> RGB, like osu-framework's Colour4.FromHSL.
    inline cocos2d::ccColor4B fromHSL(float h, float s, float l) {
        auto hue2rgb = [](float p, float q, float t) {
            if (t < 0) t += 1;
            if (t > 1) t -= 1;
            if (t < 1.f / 6) return p + (q - p) * 6 * t;
            if (t < 1.f / 2) return q;
            if (t < 2.f / 3) return p + (q - p) * (2.f / 3 - t) * 6;
            return p;
        };
        float q = l < 0.5f ? l * (1 + s) : l + s - l * s;
        float p = 2 * l - q;
        auto byte = [](float v) { return static_cast<GLubyte>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
        return {byte(hue2rgb(p, q, h + 1.f / 3)), byte(hue2rgb(p, q, h)), byte(hue2rgb(p, q, h - 1.f / 3)), 255};
    }

    // OverlayColourProvider for an arbitrary scheme hue (osu!: Purple 255, Orange 45, Blue 200, ...).
    struct Scheme {
        float hue;
        cocos2d::ccColor4B get(float s, float l) const { return fromHSL(hue / 360.f, s, l); }
        cocos2d::ccColor4B highlight1() const { return get(1, 0.7f); }
        cocos2d::ccColor4B colour3() const { return get(0.6f, 0.5f); }
        cocos2d::ccColor4B light3() const { return get(0.4f, 0.7f); }
        cocos2d::ccColor4B light4() const { return get(0.4f, 0.5f); }
        cocos2d::ccColor4B light1() const { return get(0.4f, 0.8f); }
        cocos2d::ccColor4B light2() const { return get(0.4f, 0.75f); }
        cocos2d::ccColor4B dark3() const { return get(0.2f, 0.25f); }
        cocos2d::ccColor4B dark4() const { return get(0.2f, 0.2f); }
        cocos2d::ccColor4B dark6() const { return get(0.2f, 0.1f); }
        cocos2d::ccColor4B foreground1() const { return get(0.1f, 0.6f); }
        cocos2d::ccColor4B background1() const { return get(0.1f, 0.4f); }
        cocos2d::ccColor4B background2() const { return get(0.1f, 0.3f); }
        cocos2d::ccColor4B background3() const { return get(0.1f, 0.25f); }
        cocos2d::ccColor4B background4() const { return get(0.1f, 0.2f); }
        cocos2d::ccColor4B background5() const { return get(0.1f, 0.15f); }
        cocos2d::ccColor4B background6() const { return get(0.1f, 0.1f); }
        cocos2d::ccColor4B content1() const { return get(0.4f, 1.f); }
        cocos2d::ccColor4B content2() const { return get(0.4f, 0.9f); }
    };
    inline cocos2d::ccColor4B lerp(cocos2d::ccColor4B a, cocos2d::ccColor4B b, float t) {
        auto mix = [t](GLubyte x, GLubyte y) { return static_cast<GLubyte>(x + (y - x) * t); };
        return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a)};
    }
}

// GD units per osu! pixel. osu! lays its UI out for a 768px-tall screen; the
// "ui-scale" setting enlarges that (phones are physically small), capped so the
// layout never gets narrower than osu!'s 4:3 minimum of 1024 pixels.
inline float unitScale() {
    auto win = cocos2d::CCDirector::sharedDirector()->getWinSize();
    float user = geode::Mod::get()->getSettingValue<int64_t>("ui-scale") / 100.f;
    float widest = win.width / win.height * 768.f / 1024.f;
    return win.height / 768.f * std::clamp(user, 0.5f, std::max(1.f, widest));
}

// Set while a full overlay (settings, etc.) is open, so the menu underneath
// stops reacting to hover. Touches are already swallowed by the overlay.
inline bool g_overlayOpen = false;

// A GD popup (or another mod's) is open over the current scene: the daily page,
// gauntlets, alerts. Their touch priority doesn't cover our menu's own
// delegates, so the menu checks this itself. Pages we run hidden don't count.
bool popupOnTop();

// The main menu's logo and buttons ignore hover and clicks.
inline bool menuBlocked() { return g_overlayOpen || popupOnTop(); }

// Open floating cards (account, now playing). They're drawn over the full
// overlays, but an overlay built while a GD popup exists (the hidden rewards /
// quests pages) gets GD's forced touch priority and would take their touches
// first: overlays let touches on these cards through.
inline std::vector<cocos2d::CCNode*> g_openCards;

inline bool touchOnOpenCard(cocos2d::CCPoint world) {
    for (auto card : g_openCards) {
        auto local = card->convertToNodeSpace(world);
        auto size = card->getContentSize();
        if (local.x >= 0 && local.y >= 0 && local.x <= size.width && local.y <= size.height) return true;
    }
    return false;
}

inline void setCardOpen(cocos2d::CCNode* card, bool open) {
    std::erase(g_openCards, card);
    if (open) g_openCards.push_back(card);
}

} // namespace lazer
