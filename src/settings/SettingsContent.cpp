#include "SettingsContent.hpp"

#include "../audio/MusicPlayer.hpp"
#include "../integrations/Ventilla.hpp"
#include "../ui/core/Text.hpp"
#include "../ui/menu/MenuBackground.hpp"
#include "../ui/overlays/BlockedSongsOverlay.hpp"
#include "../ui/overlays/FormRows.hpp"
#include "../ui/overlays/SettingsOverlay.hpp"
#include "../ui/overlays/SettingsRows.hpp"
#include "../update/Updater.hpp"
#include "Account.hpp"
#include "GDOptions.hpp"
#include "OptionDialogs.hpp"

#include <Geode/ui/GeodeUI.hpp>
#include <algorithm>
#include <cctype>
#include <unordered_set>

using namespace geode::prelude;

namespace lazer {

namespace {

    std::string lower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        return s;
    }

    std::string percent(float v) { return fmt::format("{}%", int(std::round(v * 100))); }
}

// Sections in osu!'s order (osu.Game/Overlays/SettingsOverlay.cs: General, Skin,
// Input, User Interface, Gameplay, Audio, Graphics, Online, Maintenance), plus an
// Editor section for GD's thirty editor options. Our settings and GD's options
// are mixed by topic, as osu! doesn't split "client" from "game" either.
void buildSettings(SettingsOverlay* overlay, MenuLayer* menu, MenuBackground* background) {
    float w = overlay->rowWidth();
    float k = overlay->k();
    auto mod = Mod::get();

    auto gd = std::make_shared<GDOptions>();
    overlay->keepAlive(gd);

    // GD's options by their ID (GameSettingsLayer::addToggle). An ID this GD
    // doesn't have is skipped; one listed nowhere lands under Maintenance >
    // "More GD options" at the end, so nothing goes missing.
    std::unordered_set<size_t> placed;
    auto addGDToggle = [&](size_t index, char const* label) {
        placed.insert(index);
        auto const& t = gd->toggles()[index];
        auto toggle = t; // copy: rows outlive this function
        auto row = FormToggleRow::create(
            label ? std::string(label) : t.label, w, k,
            [gd, toggle] { return gd->isOn(toggle); },
            [gd, toggle] { return gd->toggle(toggle); }
        );
        row->setTooltip(t.description);
        // Search still finds an option by GD's tab ("gd visual", "practice").
        auto tab = gd->pageName(t);
        row->addKeywords(lower("gd " + tab + (label ? " " + t.label : "")));
        overlay->addRow(row);
    };
    auto addGD = [&](int id, char const* label = nullptr) {
        auto const& all = gd->toggles();
        for (size_t i = 0; i < all.size(); i++) {
            if (all[i].id == id && !placed.contains(i)) return addGDToggle(i, label);
        }
    };
    auto addGDs = [&](std::initializer_list<int> ids) {
        for (int id : ids) addGD(id);
    };

    // One of our bool settings in mod.json as a switch, with osu!'s revert to default.
    auto modToggle = [&](char const* label, char const* key, char const* tooltip) {
        std::string name = key;
        auto row = FormToggleRow::create(
            label, w, k,
            [mod, name] { return mod->getSettingValue<bool>(name); },
            [mod, name] {
                bool v = !mod->getSettingValue<bool>(name);
                mod->setSettingValue<bool>(name, v);
                return v;
            }
        );
        if (tooltip && *tooltip) row->setTooltip(tooltip);
        if (auto setting = mod->getSetting(name)) {
            row->setDefault([setting] { return setting->isDefaultValue(); }, [setting] { setting->reset(); });
        }
        overlay->addRow(row);
        return row;
    };

    // One of our int / float settings as a slider: `toBar` / `fromBar` map the
    // setting's value to the bar (0..1) and back, `apply` (optional) puts a new
    // value into effect. The revert button and the bar's default mark come
    // from the setting's default.
    auto modSlider = [&](char const* label, char const* key, std::function<float(double)> toBar,
                         std::function<double(float)> fromBar, std::function<std::string(float)> format,
                         std::function<void(float)> apply = {}) {
        auto setting = mod->getSetting(key);
        bool isInt = typeinfo_pointer_cast<IntSettingV3>(setting) != nullptr;
        std::string name = key;
        auto get = [mod, name, isInt, toBar] {
            return toBar(isInt ? double(mod->getSettingValue<int64_t>(name)) : mod->getSettingValue<double>(name));
        };
        auto set = [mod, name, isInt, fromBar, apply](float v) {
            double value = fromBar(v);
            if (isInt) mod->setSettingValue<int64_t>(name, int64_t(std::llround(value)));
            else mod->setSettingValue<double>(name, value);
            if (apply) apply(v);
        };
        auto row = FormSliderRow::create(label, w, k, get, set, std::move(format));
        if (setting) {
            row->setDefault([setting] { return setting->isDefaultValue(); },
                            [setting, get, apply] { setting->reset(); if (apply) apply(get()); });
            if (auto i = typeinfo_pointer_cast<IntSettingV3>(setting)) row->setDefaultPosition(toBar(double(i->getDefaultValue())));
            if (auto f = typeinfo_pointer_cast<FloatSettingV3>(setting)) row->setDefaultPosition(toBar(f->getDefaultValue()));
        }
        overlay->addRow(row);
        return row;
    };

    // SettingsNote under a row while its change waits for the menu to load
    // again (the overlay is built with the menu, so the note goes then).
    auto untilReload = [&](SettingsRow* row, char const* key, char const* text) {
        std::string name = key;
        auto setting = mod->getSetting(name);
        bool isBool = typeinfo_pointer_cast<BoolSettingV3>(setting) != nullptr;
        bool startBool = isBool && mod->getSettingValue<bool>(name);
        int64_t startInt = isBool ? 0 : mod->getSettingValue<int64_t>(name);
        row->setNote(SettingsRow::NoteType::Informational, text, [mod, name, isBool, startBool, startInt] {
            return isBool ? mod->getSettingValue<bool>(name) != startBool : mod->getSettingValue<int64_t>(name) != startInt;
        });
    };
    constexpr auto NEXT_MENU = "Applies the next time the menu loads.";

    // --- General ---
    overlay->beginSection("General", icon::GEAR);
    overlay->addSubsection("Updates");
    modToggle("Check for updates on start", "check-updates",
              "Lazer UI isn't on the Geode index: it checks GitHub for new versions and offers to install them.");
    overlay->addRow(FormButtonRow::create(fmt::format("Check for updates ({})", mod->getVersion().toVString()), w, k,
                                      [] { updater::checkManually(); }));

    overlay->addSubsection("Mods");
    overlay->addRow(FormButtonRow::create("All Lazer UI settings", w, k, [mod] { openSettingsPopup(mod); }));
    overlay->addRow(FormButtonRow::create("Geode mods", w, k, [] { openModsList(); }));

    // --- Appearance (osu!'s "Skin") ---
    overlay->beginSection("Appearance", icon::SHIRT);
    overlay->addSubsection("Main menu");
    untilReload(modToggle("Use player cube colors", "player-icon-colors",
              "Use your saved primary and secondary colors for the large cube. Turn off for the original contrast colors. Applies next time the menu loads."),
                "player-icon-colors", NEXT_MENU);
    modToggle("Main menu bottom text", "menu-bottom-text", "The line along the bottom of the main menu.");

    overlay->addSubsection("Background");
    modSlider("Background dim", "background-dim",
              [](double v) { return float(v / 100); }, [](float v) { return std::round(v * 100); }, percent,
              [background](float v) { if (background) background->setDim(v); });
    untilReload(modToggle("Blur background", "background-blur", "Applies the next time the menu loads."),
                "background-blur", NEXT_MENU);
    untilReload(modToggle("Background triangles", "background-triangles", "Applies the next time the menu loads."),
                "background-triangles", NEXT_MENU);

    overlay->addSubsection("Parallax");
    // Slider 0..1 covers 0%..8%, in steps of 0.5%. Applies live: the menu reads it every frame.
    auto parallaxRow = [&](char const* name, char const* key, char const* tooltip) {
        modSlider(name, key, [](double v) { return float(v / 8.0); }, [](float v) { return std::round(v * 16) / 2.0; },
                  [](float v) { return fmt::format("{}%", std::round(v * 16) / 2.0); })
            ->setTooltip(tooltip);
    };
    parallaxRow("Background parallax", "parallax-background", "How far the background moves with the mouse (on phones, the tilt).");
    parallaxRow("Menu parallax", "parallax-menu", "How far the main menu's buttons move. Less than the background makes them float over it.");
#ifdef GEODE_IS_MOBILE
    modToggle("Tilt parallax", "tilt-parallax", "Move the menu with the phone's tilt (gyroscope and accelerometer).");
#endif

    overlay->addSubsection("Intro");
    modToggle("Intro and outro", "intro", "Animated intro when the game starts, and an outro when you quit.");
    auto classicIntro = modToggle("Classic intro", "classic-intro",
              "The intro from before v0.6.4: osu!'s triangles theme, \"welcome to geometry dash\" and the logo drawing itself in, instead of Dash. Plays next time the game starts.");
    {
        bool start = mod->getSettingValue<bool>("classic-intro");
        classicIntro->setNote(SettingsRow::NoteType::Informational, "Plays the next time the game starts.",
                              [mod, start] { return mod->getSettingValue<bool>("classic-intro") != start; });
    }

    overlay->addSubsection("Player");
    addGDs({60, 61, 62, 96, 196, 197});

    // --- Input ---
    overlay->beginSection("Input", icon::KEYBOARD);
    overlay->addSubsection("Mouse");
#ifdef GEODE_IS_WINDOWS
    modToggle("osu! cursor", "custom-cursor", "osu!'s menu cursor instead of the system pointer.");
    // Slider 0..1 covers 0.5x..2x, in steps of 0.1.
    auto cursorSizeRow = modSlider(
        "Cursor size", "cursor-size",
        [](double v) { return float((v - 0.5) / 1.5); },
        [](float v) { return std::round((0.5 + v * 1.5) * 10) / 10.0; },
        [](float v) { return fmt::format("{:.1f}x", std::round((0.5 + v * 1.5) * 10) / 10.0); }
    );
    cursorSizeRow->setShownIf([mod] { return mod->getSettingValue<bool>("custom-cursor"); });
    auto cursorRotateRow = modToggle("Cursor rotation", "cursor-rotation",
                                     "Tilts as it moves, and turns to follow the mouse while you drag.");
    cursorRotateRow->setShownIf([mod] { return mod->getSettingValue<bool>("custom-cursor"); });
#endif
    addGDs({24, 128});
    overlay->addSubsection("Clicks");
    addGDs({177, 176});
    overlay->addSubsection("Two players");
    addGDs({10, 11});
#ifdef GEODE_IS_DESKTOP
    overlay->addSubsection("Keyboard");
    // As GD's editor pause menu opens it: no settings popup behind it.
    overlay->addRow(FormButtonRow::create("Keybindings", w, k, [] { KeybindingsLayer::create(nullptr)->show(); }));
#endif
    overlay->addSubsection("Controller");
    auto promptsRow = modToggle("Hide gamepad button prompts", "hide-controller-prompts",
              "GD's controller glyphs (A, B, Start...) beside buttons while a gamepad is connected. GD's keybinding screens keep them. Applies to screens opened after the change.");
    {
        bool start = mod->getSettingValue<bool>("hide-controller-prompts");
        promptsRow->setNote(SettingsRow::NoteType::Informational, "Applies to screens opened from now on.",
                            [mod, start] { return mod->getSettingValue<bool>("hide-controller-prompts") != start; });
    }
    addGD(28);

    // --- User Interface ---
    overlay->beginSection("User Interface", icon::LAYERS);
    overlay->addSubsection("General");
    // Slider 0..1 covers 50%..200%, in steps of 5%.
    auto scaleRow = modSlider(
        "UI scale", "ui-scale",
        [](double v) { return float((v - 50) / 150); },
        [](float v) { return 50.0 + std::round(v * 30) * 5; },
        [](float v) { return fmt::format("{}%", 50 + int(std::round(v * 30)) * 5); }
    );
    scaleRow->setTooltip("Size of the menus. Takes effect next time the menu loads.");
    untilReload(scaleRow, "ui-scale", NEXT_MENU);
    addGDs({168, 167});
    overlay->addSubsection("Level browser");
    addGDs({93, 84, 73, 126, 109});
    overlay->addSubsection("Song select");
    modToggle("Dancing panels", "idle-dance",
              "Left alone in song select for a while, the level panels sway gently to the music.");
    overlay->addSubsection("Pause menu");
    modToggle("Lazer pause and results", "restyle-gameplay",
              "The pause menu and the level complete screen the osu! way. GD's options and other mods' pause buttons stay reachable from them.");
    addGDs({15, 249});

    // --- Gameplay ---
    overlay->beginSection("Gameplay", icon::CIRCLE_PLAY);
    overlay->addSubsection("General");
    addGDs({26, 52, 203, 192});
    overlay->addSubsection("HUD");
    addGDs({-1, 40, 145, 135});
    overlay->addSubsection("Guides");
    addGDs({129, 130, 140, 141});
    overlay->addSubsection("Effects");
    addGDs({172, 14, 72});
    overlay->addSubsection("Practice");
    addGD(71);
    // GD has two "Hide Attempts": 135 (normal mode, above) and this one.
    addGD(134, "Hide Attempts In Practice");
    addGDs({27, 234, 68, 146, 100, 212, -2});
    overlay->addSubsection("Hitboxes");
    addGDs({166, 171, 213, 179, 214, 217, 174});

    // --- Editor ---
    overlay->beginSection("Editor", icon::PEN);
    overlay->addSubsection("Playtest");
    addGDs({46, 2, 79, 102, 150, 149, 152, 125});
    overlay->addSubsection("Display");
    addGDs({44, 43, 58, 39, 78, 137, 195, 248, 181, 215, 151});
    overlay->addSubsection("Controls");
    addGDs({97, 57, 59, 103, 242, 245, 112, 169});
    overlay->addSubsection("Menus");
    addGDs({191, 247, 156, 13});

    // --- Audio ---
    overlay->beginSection("Audio", icon::VOLUME);
    overlay->addSubsection("Volume");
    overlay->addRow(FormSliderRow::create(
        "Music", w, k,
        [] { return GameManager::get()->m_bgVolume; },
        [](float v) {
            GameManager::get()->m_bgVolume = v;
            FMODAudioEngine::sharedEngine()->setBackgroundMusicVolume(v);
        },
        percent
    ));
#ifdef GEODE_IS_WINDOWS
    // osu!'s VolumeSettings: right after the master volume.
    modSlider("Master (window inactive)", "inactive-volume",
              [](double v) { return float(v / 100); }, [](float v) { return std::round(v * 100); }, percent)
        ->setTooltip("While the game's window isn't focused, everything it plays fades down to this share of its volume.");
#endif
    overlay->addRow(FormSliderRow::create(
        "Effects", w, k,
        [] { return GameManager::get()->m_sfxVolume; },
        [](float v) {
            GameManager::get()->m_sfxVolume = v;
            FMODAudioEngine::sharedEngine()->setEffectsVolume(v);
        },
        percent
    ));
    modSlider("Interface sounds", "ui-sound-volume",
              [](double v) { return float(v / 100); }, [](float v) { return std::round(v * 100); }, percent);
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_MACOS)
    modToggle("Scroll to change volume", "scroll-volume",
              "The mouse wheel turns the music up and down wherever nothing else scrolls, and anywhere in the menus with Alt held. Scroll over the effects or interface meter to change that one.");
#endif

    overlay->addSubsection("Menu music");
    untilReload(modToggle("Play level songs in the menu", "music-player",
              "Plays your downloaded levels' songs instead of the menu theme, with the level's thumbnail as the background. Applies the next time the menu loads."),
                "music-player", NEXT_MENU);
    auto blockedRow = FormButtonRow::create("Blocked songs", w, k, [overlay] {
        overlay->close();
        BlockedSongsOverlay::present();
    });
    blockedRow->setTooltip("Songs you blocked in the music player (the ban button): unblock them one by one or all at once.");
    blockedRow->setShownIf([] { return MusicPlayer::get().blockedCount() > 0; });
    overlay->addRow(blockedRow);

    overlay->addSubsection("Songs");
    overlay->addRow(FormButtonRow::create("Song browser", w, k, [] {
        // A drop-down layer, shown like Soundtracks below.
        auto layer = GJSongBrowser::create();
        if (!layer) return;
        CCDirector::get()->getRunningScene()->addChild(layer, 100);
        layer->showLayer(false);
    }));
    // GD's own settings open this through OptionsLayer::onSoundtracks, which
    // hides that layer first and crashes when the layer was never shown.
    // The 2.2091 bindings have no Mac address for SongsLayer::create: no row there.
#ifndef GEODE_IS_MACOS
    overlay->addRow(FormButtonRow::create("Soundtracks", w, k, [] {
        // The way GD shows its drop-down layers (GJMoreGamesLayer): into the
        // scene first, then the slide-in.
        auto layer = SongsLayer::create();
        if (!layer) return;
        CCDirector::get()->getRunningScene()->addChild(layer, 100);
        layer->showLayer(false);
    }));
#endif
    addGDs({33, 18, 83});
    overlay->addSubsection("Quality");
    addGDs({142, 159, 144});

    // JoseII's Ventilla, when it's installed: its radio in place of the songs,
    // and its own options as rows here (written to its settings, which it
    // watches, so they take effect right away).
    if (auto ventillaMod = ventilla::mod()) {
        overlay->addSubsection("Ventilla radio");
        auto radioRow = FormToggleRow::create(
            "Radio in the menus", w, k,
            [mod] { return mod->getSettingValue<bool>("ventilla-radio"); },
            [mod] {
                bool on = !mod->getSettingValue<bool>("ventilla-radio");
                MusicPlayer::get().setRadio(on);
                return on;
            }
        );
        radioRow->setTooltip("Ventilla's live radio as the menu music instead of your levels' songs. Off: your songs play and the radio keeps quiet in the menus. The music player has the same switch.");
        if (auto setting = typeinfo_pointer_cast<BoolSettingV3>(mod->getSetting("ventilla-radio"))) {
            radioRow->setDefault([setting] { return setting->isDefaultValue(); },
                                 [setting] { MusicPlayer::get().setRadio(setting->getDefaultValue()); });
        }
        overlay->addRow(radioRow);

        // Ventilla's toggles: its setting key, our label, the tooltip.
        auto theirs = [&](char const* key, char const* label, char const* tooltip) {
            if (!ventillaMod->hasSetting(key)) return;
            std::string k2 = key;
            auto row = FormToggleRow::create(
                label, w, k,
                [ventillaMod, k2] { return ventillaMod->getSettingValue<bool>(k2); },
                [ventillaMod, k2] {
                    bool v = !ventillaMod->getSettingValue<bool>(k2);
                    ventillaMod->setSettingValue<bool>(k2, v);
                    return v;
                }
            );
            if (tooltip && *tooltip) row->setTooltip(tooltip);
            overlay->addRow(row);
        };
        if (ventillaMod->hasSetting("volume")) {
            overlay->addRow(FormSliderRow::create(
                "Radio volume", w, k,
                [ventillaMod] { return ventillaMod->getSettingValue<int64_t>("volume") / 100.f; },
                [ventillaMod](float v) { ventillaMod->setSettingValue<int64_t>("volume", int64_t(std::round(v * 100))); },
                percent
            ));
        }
        theirs("fade-in", "Fade the radio in", "The radio fades in over a moment when it starts, instead of cutting in.");

        overlay->addSubsection("Radio outside the menus");
        theirs("play-in-normal-mode", "In levels", "The radio instead of the level's song in normal mode.");
        theirs("play-in-practice-mode", "In practice mode", "The radio instead of the level's song in practice mode.");
        theirs("play-in-pause-menu", "In the pause menu", "");
        theirs("play-in-editor", "In the editor", "");
#ifdef GEODE_IS_DESKTOP
        theirs("play-in-background", "While the game is in the background", "Keeps streaming when you switch to another window.");
#endif

        overlay->addSubsection("Radio in GD's other rooms");
        theirs("shop.mp3", "The shop", "");
        theirs("shop3.mp3", "The community shop", "");
        theirs("shop4.mp3", "The mechanic shop", "");
        theirs("shop5.mp3", "The diamond shop", "");
        theirs("secretShop.mp3", "The secret shop", "");
        theirs("secretLoop.mp3", "The treasure room and the vault", "");
        theirs("secretLoop02.mp3", "The vault of secrets", "");
        theirs("secretLoop03.mp3", "The chamber of time", "");
        theirs("secretLoop04.mp3", "The wraith", "");
        theirs("tower01.mp3", "The tower", "");
        theirs("extras", "Everywhere else", "Any other screen with its own music.");

        overlay->addSubsection("Ventilla's buttons");
        theirs("show-button-in-main-menu", "In the toolbar", "Ventilla's button (its popup: what's playing, its volume) in the main menu's toolbar. Takes effect the next time the menu loads.");
        theirs("show-button-in-pause-menu", "In the pause menu", "");
        theirs("show-button-in-editor-pause", "In the editor's pause menu", "");
    }

    // --- Graphics ---
    overlay->beginSection("Graphics", icon::DESKTOP);
#ifdef GEODE_IS_DESKTOP
    // GD's mobile builds have no video options (or keybindings) screen.
    overlay->addSubsection("Display");
    overlay->addRow(FormButtonRow::create("Fullscreen, resolution, texture quality & FPS", w, k, [] {
#ifdef GEODE_IS_WINDOWS
        showGraphicsDialog();
#else
        VideoOptionsLayer::create()->show();
#endif
    }));
#endif
    overlay->addSubsection("Performance");
    addGDs({108, 136, 66, 155, 82});

    // --- Online ---
    overlay->beginSection("Online", icon::GLOBE);
    overlay->addSubsection("Account");
    overlay->addRow(InfoRow::create(w, k, icon::USER,
        [] { return account::loggedIn() ? account::username() : std::string("not logged in"); },
        [] {
            if (account::busy()) return "working...";
            return account::loggedIn() ? "your progress can be saved online and loaded on other devices"
                              : "log in to keep your progress safe online";
        }
    ));
    auto accountButton = [&](char const* label, char const* tooltip, bool whenLoggedIn,
                             std::function<void()> action, bool dangerous = false) {
        auto row = FormButtonRow::create(label, w, k, std::move(action), dangerous);
        row->setTooltip(tooltip);
        row->setShownIf([whenLoggedIn] { return account::loggedIn() == whenLoggedIn; });
        overlay->addRow(row);
    };
    accountButton("Save", "Back up your progress to your account.", true,
                  [] { account::save(); });
    accountButton("Load", "Replace the progress on this device with your online backup.", true,
                  [] { account::load(); });
    accountButton("Refresh login", "Log in again, e.g. after changing your password.", true,
                  [] { account::refreshLogin(); });
    accountButton("Manage account", "Open account management on the Geometry Dash website.", true,
                  [] { account::manage(); });
    accountButton("Unlink account", "Log out of your account on this device.", true,
                  [] { account::unlink(); }, true);
    accountButton("Log in", "Log in to an existing account.", false,
                  [] { account::logIn(); });
    accountButton("Register", "Create a new account.", false,
                  [] { account::registerAccount(); });
    overlay->addSubsection("Comments & leaderboards");
    addGDs({94, 90, 99});
    overlay->addSubsection("Parental");
    // 2.209 puts these behind its own gate (a sum to solve), so they stay GD's.
    overlay->addRow(FormButtonRow::create("Parental control", w, k, [] {
        if (auto gate = ParentalGateLayer::create()) gate->show();
    }));
    // GD only adds this one for moderators.
    overlay->addSubsection("Moderation");
    addGD(235);

    // --- Maintenance ---
    overlay->beginSection("Maintenance", icon::WRENCH);
    overlay->addSubsection("Saving");
    addGDs({119, 127, 42});
    overlay->addSubsection("Classic");
    // GD's own options also hold what has no row here: music offset, editor
    // scroll and button rows, "Clear Plat. Saves".
    overlay->addRow(FormButtonRow::create("Open classic GD settings", w, k, [menu] { menu->onOptions(nullptr); }));
    overlay->addSubsection("Misc");
    addGD(95);
    // Whatever this GD version (or another mod) adds that isn't placed above.
    overlay->addSubsection("More GD options");
    size_t unplaced = 0;
    for (size_t i = 0; i < gd->toggles().size(); i++) {
        if (placed.contains(i)) continue;
        addGDToggle(i, nullptr);
        unplaced++;
    }
    log::debug("GD options: {} placed by topic, {} under More GD options", placed.size() - unplaced, unplaced);

    overlay->finish();
}

} // namespace lazer
