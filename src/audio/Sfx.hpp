#pragma once

#include <string>

namespace FMOD { class Channel; }

namespace lazer::sfx {

// UI sounds, played on their own channel group: the "UI sound volume" setting
// is their volume, GD's SFX volume doesn't apply.
// Names are files in resources/sounds without the extension. Sounds from
// osu-resources by ppy Pty Ltd (CC-BY-NC 4.0).
namespace sound {
    // Main menu (osu.Game/Screens/Menu)
    inline constexpr char const* MENU_BUTTON_HOVER = "menu-button-hover";
    inline constexpr char const* MENU_PLAY_SELECT = "menu-button-play-select";
    inline constexpr char const* MENU_DEFAULT_SELECT = "menu-button-default-select";
    inline constexpr char const* LOGO_SELECT = "menu-osu-logo-select";
    inline constexpr char const* LOGO_SWOOSH = "menu-osu-logo-swoosh";
    inline constexpr char const* BACK_TO_LOGO = "menu-back-to-logo";
    inline constexpr char const* LOGO_HEARTBEAT = "menu-osu-logo-heartbeat";
    inline constexpr char const* LOGO_DOWNBEAT = "menu-osu-logo-downbeat";

    // HoverSampleSet.Default / Button / ButtonSidebar
    inline constexpr char const* DEFAULT_HOVER = "ui-default-hover";
    inline constexpr char const* DEFAULT_SELECT = "ui-default-select";
    inline constexpr char const* BUTTON_HOVER = "ui-button-hover";
    inline constexpr char const* BUTTON_SELECT = "ui-button-select";
    inline constexpr char const* SIDEBAR_HOVER = "ui-button-sidebar-hover";
    inline constexpr char const* SIDEBAR_SELECT = "ui-button-sidebar-select";

    inline constexpr char const* CHECK_ON = "ui-check-on";
    inline constexpr char const* CHECK_OFF = "ui-check-off";
    inline constexpr char const* NOTCH_TICK = "ui-notch-tick";
    inline constexpr char const* CURSOR_TAP = "ui-cursor-tap"; // MenuCursorContainer

    // SettingsPanel pops in with its own sample and out with the default one;
    // WaveContainer has its own pair.
    inline constexpr char const* SETTINGS_POP_IN = "ui-settings-pop-in";
    inline constexpr char const* OVERLAY_POP_IN = "ui-overlay-pop-in";
    inline constexpr char const* OVERLAY_POP_OUT = "ui-overlay-pop-out";
    inline constexpr char const* WAVE_POP_IN = "ui-wave-pop-in";
    inline constexpr char const* WAVE_POP_OUT = "ui-overlay-big-pop-out";
    // DialogOverlay / PopupDialog buttons.
    inline constexpr char const* DIALOG_POP_IN = "ui-dialog-pop-in";
    inline constexpr char const* DIALOG_POP_OUT = "ui-dialog-pop-out";
    inline constexpr char const* DIALOG_OK_SELECT = "ui-dialog-ok-select";
    inline constexpr char const* DIALOG_CANCEL_SELECT = "ui-dialog-cancel-select";
    inline constexpr char const* DIALOG_DANGEROUS_TICK = "ui-dialog-dangerous-tick";
    inline constexpr char const* DIALOG_DANGEROUS_SELECT = "ui-dialog-dangerous-select";
}

// Gameplay samples (osu.Game.Resources/Samples/Gameplay).
namespace gameplay {
    inline constexpr char const* PAUSE_LOOP = "gameplay-pause-loop";
}

// Outro audio, from osu-resources: the "see you next time" voice line.
namespace cue {
    inline constexpr char const* SEEYA = "intro-seeya";
    // The classic intro's theme: the triangles theme's opening, osu!'s voice taken out of its first second.
    inline constexpr char const* INTRO = "intro-triangles";
}

// The "Interface sounds" setting, 0-1.
float uiVolume();

// Loads a sound now, so its first play doesn't stall the frame decoding it.
void preload(char const* name);

// Plays a cue (no debounce, no pitch variation) at the UI sound volume, and
// gives back its channel (null when it didn't play), to follow its position.
FMOD::Channel* playCue(char const* name);

// Plays `name` looping forever at `volume` (whatever the setting), for the
// caller to fade and stop through its channel.
FMOD::Channel* playLoop(char const* name, float volume);

// The same for an audio file by path (one of GD's songs), streamed rather
// than decoded whole, from `startMs` in. preloadFile opens it ahead of time.
void preloadFile(std::string const& path);
FMOD::Channel* playCueFile(std::string const& path, unsigned startMs = 0);

// Plays `name` at `frequency` (speed and pitch, like osu!'s channel Frequency),
// randomised by +-pitchVariation. Repeats of the same sound within 20 ms are
// dropped (OsuGameBase.SAMPLE_DEBOUNCE_TIME).
void play(char const* name, float pitchVariation = 0.f, float frequency = 1.f);

// HoverSounds: +-0.02 pitch, and one debounce shared by every hover sound.
void hover(char const* name);

// HoverClickSounds: +-0.01 pitch.
void click(char const* name);

} // namespace lazer::sfx
