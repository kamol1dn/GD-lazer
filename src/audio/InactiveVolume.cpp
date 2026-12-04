// osu!'s inactive audio dimming (OsuGame.updateActiveState): while the
// window isn't focused, everything the game plays is turned down to the
// "Master (window inactive)" volume (OsuSetting.VolumeInactive), over 4 s
// (OutQuint), and back up over 400 ms (OutQuint) once it is.
//
// GD itself does nothing to its audio when it loses the focus outside a level
// (it keeps running at full rate; a level pauses itself), and never touches
// FMOD's master channel group: its music and effects volumes are the volumes
// of two groups under it, and our interface sounds and Ventilla's radio play
// under it too. So the fade is the master group's volume, a multiplier on top
// of every volume the player sets, which are never written.
// Android pauses the app in the background instead: nothing to do there.
#include "../ui/core/Easing.hpp"

#include <Geode/Geode.hpp>
#include <Geode/fmod/fmod.hpp>

using namespace geode::prelude;

#ifdef GEODE_IS_WINDOWS
namespace {
    bool gdFocused() {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        return pid == GetCurrentProcessId();
    }

    float inactiveVolume() {
        auto mod = Mod::get();
        if (!mod->getSettingValue<bool>("enabled")) return 1;
        return mod->getSettingValue<int64_t>("inactive-volume") / 100.f;
    }

    class InactiveVolume : public CCObject {
    public:
        void update(float dt) override {
            bool active = gdFocused();
            if (active != m_active) {
                m_active = active;
                if (active) m_fade.to(1, 400, lazer::Easing::OutQuint);
                else m_fade.to(inactiveVolume(), 4000, lazer::Easing::OutQuint);
            }
            m_fade.update(dt);
            float volume = m_fade.get();
            if (volume == m_applied) return;
            auto engine = FMODAudioEngine::sharedEngine();
            FMOD::ChannelGroup* master = nullptr;
            if (!engine || !engine->m_system || engine->m_system->getMasterChannelGroup(&master) != FMOD_OK || !master) return;
            master->setVolume(volume);
            m_applied = volume;
        }

    private:
        bool m_active = true;
        lazer::Tweened<float> m_fade {1.f};
        float m_applied = 1;
    };
}

$on_mod(Loaded) {
    // Never freed: the scheduler ticks it for the whole session.
    CCScheduler::get()->scheduleUpdateForTarget(new InactiveVolume(), 0, false);
}
#endif
