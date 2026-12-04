#include "AudioFilter.hpp"

#include <Geode/Geode.hpp>
#include <Geode/fmod/fmod.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace lazer {

namespace {
    // FMOD's multiband EQ takes 20 Hz to 22 kHz.
    constexpr float FMOD_MIN_HZ = 20;
    constexpr float FMOD_MAX_HZ = 22000;
    // BQFParameters.fQ in osu!'s filter (a Butterworth-like 0.7).
    constexpr float Q = 0.7f;
}

AudioFilter::AudioFilter(Type type)
    : m_type(type),
      // getInitialCutoff: a high-pass starts at 1 Hz, a low-pass at the top.
      m_cutoff(type == Type::HighPass ? 1.f : MAX_LOWPASS_CUTOFF) {}

AudioFilter::~AudioFilter() {
    detach();
}

void AudioFilter::cutoffTo(float hz, double durationMs, Easing easing) {
    m_cutoff.to(hz, durationMs, easing);
    apply();
}

void AudioFilter::update(float dt) {
    m_cutoff.update(dt);
    apply();
}

void AudioFilter::remove() {
    m_cutoff.set(m_type == Type::HighPass ? 1.f : MAX_LOWPASS_CUTOFF);
    detach();
}

// updateFilter: at rest it leaves the signal (osu!'s workaround for BASS
// misbehaving at those extremes; here it also means no filter is ever left
// in the music doing nothing).
void AudioFilter::apply() {
    float hz = m_cutoff.get();
    bool rest = m_type == Type::LowPass ? hz >= MAX_LOWPASS_CUTOFF : hz <= 1;
    if (rest) {
        detach();
        return;
    }
    if (!attach()) return;
    static_cast<FMOD::DSP*>(m_dsp)->setParameterFloat(FMOD_DSP_MULTIBAND_EQ_A_FREQUENCY,
                                                      std::clamp(hz, FMOD_MIN_HZ, FMOD_MAX_HZ));
}

// On the music's channel group, as osu!'s are on its track mixer: effects
// and the interface sounds aren't touched.
bool AudioFilter::attach() {
    if (m_dsp) return true;
    auto engine = FMODAudioEngine::sharedEngine();
    if (!engine || !engine->m_system || !engine->m_backgroundMusicChannel) return false;
    FMOD::DSP* dsp = nullptr;
    if (engine->m_system->createDSPByType(FMOD_DSP_TYPE_MULTIBAND_EQ, &dsp) != FMOD_OK || !dsp) return false;
    // A 12 dB/octave biquad, as BASS_FX's BQF low-pass and high-pass are.
    dsp->setParameterInt(FMOD_DSP_MULTIBAND_EQ_A_FILTER, m_type == Type::LowPass
        ? FMOD_DSP_MULTIBAND_EQ_FILTER_LOWPASS_12DB : FMOD_DSP_MULTIBAND_EQ_FILTER_HIGHPASS_12DB);
    dsp->setParameterFloat(FMOD_DSP_MULTIBAND_EQ_A_Q, Q);
    dsp->setParameterFloat(FMOD_DSP_MULTIBAND_EQ_A_FREQUENCY, std::clamp(m_cutoff.get(), FMOD_MIN_HZ, FMOD_MAX_HZ));
    auto group = engine->m_backgroundMusicChannel;
    if (group->addDSP(FMOD_CHANNELCONTROL_DSP_HEAD, dsp) != FMOD_OK) {
        dsp->release();
        return false;
    }
    m_dsp = dsp;
    m_group = group;
    log::debug("Audio filter ({}) on the music", m_type == Type::LowPass ? "low-pass" : "high-pass");
    return true;
}

void AudioFilter::detach() {
    if (!m_dsp) return;
    auto dsp = static_cast<FMOD::DSP*>(m_dsp);
    static_cast<FMOD::ChannelGroup*>(m_group)->removeDSP(dsp);
    dsp->release();
    m_dsp = nullptr;
    m_group = nullptr;
    log::debug("Audio filter ({}) off the music", m_type == Type::LowPass ? "low-pass" : "high-pass");
}

} // namespace lazer
