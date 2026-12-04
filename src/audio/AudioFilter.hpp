#pragma once

#include "../ui/core/Easing.hpp"

namespace lazer {

// osu!'s AudioFilter (osu.Game/Audio/Effects/AudioFilter.cs): a low- or
// high-pass biquad on the music whose cutoff can be tweened. It's only in the
// signal while it does something: a low-pass at the top cutoff and a high-pass
// at 1 Hz or below take themselves out, as osu!'s do. Destroying it (or
// remove()) always takes it out.
class AudioFilter {
public:
    enum class Type { LowPass, HighPass };

    // AudioFilter.MAX_LOWPASS_CUTOFF: nyquist - 1 Hz.
    static constexpr float MAX_LOWPASS_CUTOFF = 22049;

    explicit AudioFilter(Type type = Type::LowPass);
    ~AudioFilter();
    AudioFilter(AudioFilter const&) = delete;
    AudioFilter& operator=(AudioFilter const&) = delete;

    // CutoffTo: osu!'s transforms default to no easing.
    void cutoffTo(float hz, double durationMs = 0, Easing easing = Easing::None);
    // Advances the cutoff's tween; call each frame while it runs.
    void update(float dt);
    float cutoff() const { return m_cutoff.get(); }
    bool attached() const { return m_dsp != nullptr; }
    // RemoveAndDisposeImmediately: out of the signal now, at rest.
    void remove();

private:
    void apply();
    bool attach();
    void detach();

    Type m_type;
    Tweened<float> m_cutoff;
    void* m_dsp = nullptr;   // FMOD::DSP
    void* m_group = nullptr; // FMOD::ChannelGroup it was added to
};

} // namespace lazer
