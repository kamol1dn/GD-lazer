// osu!'s pause loop (osu.Game/Screens/Play/GameplayMenuOverlay.cs): the
// looping Gameplay/pause-loop sample at volume 0, faded to targetVolume (1
// while the overlay is visible and the window active, else 0) over
// TRANSITION_DURATION (200 ms) with InQuint when the overlay pops in, and with
// OutQuad when it pops out, then stopped. A change of window focus tweens it
// to the new target over 1000 ms (Out): an unfocused window pauses in silence.
// It plays through the interface sounds' channel group, so on top of it the
// "Interface sounds" setting scales it and InactiveVolume's master fade
// applies, as osu!'s inactive master volume does to its samples.
//
// GD pauses the level's music and effects while paused, so the loop plays
// over silence. The ticker lives for the session, apart from the pause menu,
// so a fade-out finishes after the menu has gone.
#include "PauseLoop.hpp"

#include "../ui/core/Easing.hpp"
#include "Sfx.hpp"

#include <Geode/Geode.hpp>
#include <Geode/fmod/fmod.hpp>

using namespace geode::prelude;

namespace lazer::pauseloop {

namespace {
    constexpr double TRANSITION_MS = 200; // GameplayMenuOverlay.TRANSITION_DURATION
    constexpr double FOCUS_MS = 1000;     // the windowActive tween

    bool windowActive() {
#ifdef GEODE_IS_WINDOWS
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        return pid == GetCurrentProcessId();
#else
        return true;
#endif
    }

    class Loop : public CCObject {
    public:
        static Loop* get() {
            static Loop* loop = nullptr;
            if (!loop) {
                // Never freed: the scheduler ticks it for the whole session.
                loop = new Loop();
                CCScheduler::get()->scheduleUpdateForTarget(loop, 0, false);
            }
            return loop;
        }

        void start() {
            m_visible = true;
            m_active = windowActive();
            if (!playing()) {
                m_fade.set(0);
                m_channel = sfx::playLoop(sfx::gameplay::PAUSE_LOOP, 0.f);
            }
            m_fade.to(target(), TRANSITION_MS, Easing::InQuint);
            apply();
        }

        void stop() {
            m_visible = false;
            if (!playing()) return;
            m_fade.to(0, TRANSITION_MS, Easing::OutQuad);
        }

        void stopNow() {
            m_visible = false;
            m_fade.set(0);
            if (m_channel) m_channel->stop();
            m_channel = nullptr;
        }

        void update(float dt) override {
            if (!m_channel) return;
            if (!playing()) {
                m_channel = nullptr;
                return;
            }
            bool active = windowActive();
            if (active != m_active) {
                m_active = active;
                m_fade.to(target(), FOCUS_MS, Easing::Out);
            }
            bool fading = m_fade.update(dt);
            if (!m_visible && !fading) {
                stopNow();
                return;
            }
            apply();
        }

    private:
        float target() const { return m_visible && m_active ? 1.f : 0.f; }

        bool playing() const {
            bool playing = false;
            return m_channel && m_channel->isPlaying(&playing) == FMOD_OK && playing;
        }

        void apply() {
            if (m_channel) m_channel->setVolume(m_fade.get() * sfx::uiVolume());
        }

        FMOD::Channel* m_channel = nullptr;
        Tweened<float> m_fade {0.f};
        bool m_visible = false;
        bool m_active = true;
    };
}

void start() {
    Loop::get()->start();
}

void stop() {
    Loop::get()->stop();
}

void stopNow() {
    Loop::get()->stopNow();
}

} // namespace lazer::pauseloop
