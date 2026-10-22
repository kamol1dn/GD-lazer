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

        // Find the toggler this call just created.
        std::vector<CCMenuItemToggler*> all;
        collectTogglers(this, all);
        CCMenuItemToggler* created = nullptr;
        for (auto t : all) {
            if (!g_seen->contains(t)) {
                g_seen->insert(t);
                created = t;
            }
        }
        // GD hard-wraps labels for its narrow pages ("Disable Trigger\nOrb Scale").
        std::string text = label ? label : "";
        std::replace(text.begin(), text.end(), '\n', ' ');
        g_capture->push_back({
            text, "", id, description ? description : "", 0, created,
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

    // TODO(2.2091): sort the toggles by GD's tabs. The tab members aren't in the
    // bindings yet, so for now they all share one page.
    if (!m_toggles.empty()) m_pageNames.push_back("Game options");

    for (auto const& t : m_toggles) {
        log::debug("GD option: id {} '{}'", t.id, t.label);
    }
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
