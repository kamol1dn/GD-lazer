#include "GDOptions.hpp"

#include <Geode/modify/GameSettingsLayer.hpp>
#include <algorithm>
#include <unordered_set>

using namespace geode::prelude;

namespace lazer {

namespace {
    // Non-null only while GDOptions is building its hidden layer.
    std::vector<GDOptions::Toggle>* g_capture = nullptr;
    std::unordered_set<CCMenuItemToggler*>* g_seen = nullptr;

    void collectTogglers(CCNode* node, std::vector<CCMenuItemToggler*>& out) {
        if (auto t = typeinfo_cast<CCMenuItemToggler*>(node)) out.push_back(t);
        for (auto child : CCArrayExt<CCNode*>(node->getChildren())) collectTogglers(child, out);
    }
}

// 2.209 adds every toggle through here, game-variable ones too (addGVToggle is
// inlined on Windows and Mac): they come with an ID GD maps back itself.
class $modify(CaptureGameSettingsLayer, GameSettingsLayer) {
    void addToggle(char const* label, int id, char const* description, bool disabled) {
        GameSettingsLayer::addToggle(label, id, description, disabled);
        if (!g_capture) return;
        record(label, "", id, description, newToggler());
    }

#ifdef GEODE_IS_ANDROID
    // A function of its own on Android: if it doesn't go through addToggle
    // there, take its toggle here so none goes missing.
    void addGVToggle(char const* label, char const* gameVar, char const* description) {
        size_t before = g_capture ? g_capture->size() : 0;
        GameSettingsLayer::addGVToggle(label, gameVar, description);
        if (!g_capture || g_capture->size() != before) return;
        std::string key = gameVar ? gameVar : "";
        int id = -1000; // unknown: lands under "More GD options"
        if (auto parsed = utils::numFromString<int>(key)) id = *parsed;
        record(label, key, id, description, newToggler());
    }
#endif

    // The toggler the call just created.
    CCMenuItemToggler* newToggler() {
        std::vector<CCMenuItemToggler*> all;
        collectTogglers(this, all);
        CCMenuItemToggler* created = nullptr;
        for (auto t : all) {
            if (!g_seen->contains(t)) {
                g_seen->insert(t);
                created = t;
            }
        }
        return created;
    }

    void record(char const* label, std::string key, int id, char const* description, CCMenuItemToggler* toggler) {
        // GD hard-wraps labels for its narrow pages ("Disable Trigger\nOrb Scale").
        std::string text = label ? label : "";
        std::replace(text.begin(), text.end(), '\n', ' ');
        // The tab buildTabContent is filling (Gameplay, Visual, Practice, Editor, Audio, Other).
        int tab = m_buildTab;
        if (tab < 0 || tab >= int(m_tabs.size())) tab = -1;
        g_capture->push_back({
            text, std::move(key), id, description ? description : "", tab, toggler,
        });
    }
};

GDOptions::GDOptions() {
    std::unordered_set<CCMenuItemToggler*> seen;
    g_capture = &m_toggles;
    g_seen = &seen;
    // The menu's options, not a level's (that one gets the playing layer).
    m_layer = GameSettingsLayer::create(nullptr, 0);
    g_capture = nullptr;
    g_seen = nullptr;
    if (!m_layer) return;

    // GD's tab names, indexed by Toggle::page.
    for (auto const& tab : m_layer->m_tabs) m_pageNames.push_back(tab.m_name);

    for (auto const& t : m_toggles) {
        log::debug("GD option: id {} '{}' tab {}", t.id, t.label, t.page);
    }
}

std::string GDOptions::pageName(Toggle const& t) const {
    if (t.page >= 0 && t.page < int(m_pageNames.size())) return m_pageNames[t.page];
    return "";
}

bool GDOptions::isOn(Toggle const& t) const {
    // The toggler's own state already accounts for options GD shows inverted.
    if (t.toggler) return t.toggler->isToggled();
    return !t.key.empty() && GameManager::get()->getGameVariable(t.key.c_str());
}

bool GDOptions::toggle(Toggle const& t) {
    if (t.toggler) {
        t.toggler->activate();
    } else if (!t.key.empty()) {
        GameManager::get()->toggleGameVariable(t.key.c_str());
    }
    return isOn(t);
}

} // namespace lazer
