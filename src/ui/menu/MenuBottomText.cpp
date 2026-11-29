#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

// The line along the bottom of the main menu (the testers' notice) can be
// turned off (#47). The menu builds it in its own init: this one runs after
// it, so the line is already there to hide.
class $modify(LazerMenuBottomText, MenuLayer) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("MenuLayer::init", Priority::VeryLatePost);
    }

    bool init() {
        if (!MenuLayer::init()) return false;
        if (auto notice = this->getChildByID("tester-notice"_spr)) {
            notice->setVisible(Mod::get()->getSettingValue<bool>("menu-bottom-text"));
        }
        return true;
    }
};

// Turned on or off from the settings: the open menu follows at once.
$on_mod(Loaded) {
    listenForSettingChanges<bool>("menu-bottom-text", [](bool shown) {
        auto scene = CCDirector::get()->getRunningScene();
        auto menu = scene ? scene->getChildByType<MenuLayer>(0) : nullptr;
        if (auto notice = menu ? menu->getChildByID("tester-notice"_spr) : nullptr) notice->setVisible(shown);
    });
}
