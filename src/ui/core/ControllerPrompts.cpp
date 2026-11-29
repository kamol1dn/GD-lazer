// GD 2.209 draws gamepad button prompts (A, B, Start, the D-pad...) beside its
// buttons while a controller is connected. They're GD's art and sit on or
// around Lazer's screens, so they're blanked (setting "hide-controller-prompts").
// GD's keybinding screens keep theirs: there the glyph says what's bound.

#include <Geode/Geode.hpp>
#include <Geode/modify/CCSprite.hpp>
#include <Geode/modify/KeybindingsLayer.hpp>
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_ANDROID)
#include <Geode/modify/ControllerInputNode.hpp>
#endif

#include <string_view>

using namespace geode::prelude;

namespace {
    // Above zero while GD builds a keybinding glyph.
    int g_keepGlyphs = 0;

    struct KeepGlyphs {
        KeepGlyphs() { g_keepGlyphs++; }
        ~KeepGlyphs() { g_keepGlyphs--; }
    };

    bool hidePrompts() {
        auto mod = Mod::get();
        return mod->getSettingValue<bool>("enabled") && mod->getSettingValue<bool>("hide-controller-prompts");
    }
}

class $modify(LazerControllerPromptSprite, CCSprite) {
    static CCSprite* createWithSpriteFrameName(char const* name) {
        auto sprite = CCSprite::createWithSpriteFrameName(name);
        if (!sprite || !name || g_keepGlyphs > 0) return sprite;
        if (!std::string_view(name).starts_with("controllerBtn_") || !hidePrompts()) return sprite;
        // An empty rect draws nothing, whatever GD later does with its visibility or opacity.
        sprite->setTextureRect({0, 0, 0, 0});
        return sprite;
    }
};

class $modify(LazerKeybindGlyphs, KeybindingsLayer) {
    static CCSprite* buildControllerGlyph(int key, bool& isPlayer2) {
        KeepGlyphs keep;
        return KeybindingsLayer::buildControllerGlyph(key, isPlayer2);
    }
};

#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_ANDROID)
// The controller picture in GD's keybind capture.
class $modify(LazerControllerInput, ControllerInputNode) {
    bool init(InputCaptureDelegate* delegate, CCSize const& size) {
        KeepGlyphs keep;
        return ControllerInputNode::init(delegate, size);
    }
    void refreshVisuals() {
        KeepGlyphs keep;
        ControllerInputNode::refreshVisuals();
    }
};
#endif
