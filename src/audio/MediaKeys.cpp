// The keyboard's media keys drive the menu music, as in osu!: GlobalAction
// MusicNext / MusicPrev / MusicPlay are bound to TrackNext / TrackPrevious /
// PlayPause (GlobalActionContainer.cs) and handled by MusicKeyBindingHandler.cs.
//
// Geode's Windows input reads keys from GD's raw input window and sends every
// one as a KeyboardInputEvent; the media keys have no cocos key code there
// (KEY_Unknown), so they never reach CCKeyboardDispatcher, but the event still
// carries the virtual key. Raw input only reaches GD while its window has the
// focus; the foreground check below makes sure of it. We only listen: the key
// goes on to GD and Windows as before.
#include "MusicPlayer.hpp"
#include "../ui/core/Quips.hpp"

#include <Geode/Geode.hpp>

#ifdef GEODE_IS_WINDOWS
#include <Geode/utils/Keyboard.hpp>

using namespace geode::prelude;

namespace {
    bool gdFocused() {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        return pid == GetCurrentProcessId();
    }

    // osu! only allows track control where its music controller is in charge
    // (MusicController.AllowTrackControl): ours is, on the menus, while one of
    // its songs (or the radio) is on the channel. A level, the editor and song
    // select's previews own the music then.
    bool playerInCharge() {
        if (PlayLayer::get() || LevelEditorLayer::get()) return false;
        return lazer::MusicPlayer::get().isActive();
    }
}

$on_mod(Loaded) {
    KeyboardInputEvent().listen([](KeyboardInputData& data) {
        // Presses only, no repeats (MusicKeyBindingHandler.OnPressed: e.Repeat).
        if (data.action != KeyboardInputData::Action::Press) return ListenerResult::Propagate;
        auto vkey = data.native.code;
        if (vkey < VK_MEDIA_NEXT_TRACK || vkey > VK_MEDIA_PLAY_PAUSE) return ListenerResult::Propagate;
        if (!gdFocused() || !playerInCharge()) return ListenerResult::Propagate;

        // Same calls as the now playing overlay's buttons; the song ticker
        // shows the new track, as osu!'s toast does.
        auto& player = lazer::MusicPlayer::get();
        log::info("Media key {:#x}", vkey);
        switch (vkey) {
            case VK_MEDIA_NEXT_TRACK:
                player.next();
                if (lazer::quips::spam("music-skip", 4, 10.f)) lazer::quips::say("music-skip");
                break;
            case VK_MEDIA_PREV_TRACK: player.previous(); break;
            // Stop has no action of its own in osu!; here it pauses.
            case VK_MEDIA_STOP:
                if (!player.isPaused()) player.togglePause();
                break;
            case VK_MEDIA_PLAY_PAUSE: player.togglePause(); break;
        }
        return ListenerResult::Propagate;
    }).leak();
}
#endif
