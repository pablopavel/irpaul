#pragma once

#include "IREngine.h"
#include <complex>
#include <vector>

namespace irpaul
{

/** A frequency response: one complex value per frequency. Empty means "no IR". */
using Spectrum = std::vector<std::complex<double>>;

constexpr double responseLowHz = 20.0;
constexpr double responseHighHz = 20000.0;

/** n frequencies spaced evenly on a log scale from loHz to hiHz. */
std::vector<double> logFrequencies (int n, double loHz, double hiHz);

/** The frequencies the response screen works on. */
const std::vector<double>& responseFrequencies();

/** The complex response of a mono IR at each frequency, times `gain` (the gain the engine plays it at).
    Frequencies at or above the IR's Nyquist give 0. Returns an empty Spectrum for a silent IR. */
Spectrum irSpectrum (const juce::AudioBuffer<float>& ir, double irSampleRate, const std::vector<double>& hz, double gain);

/** Gain that scales an IR to unit energy: the plain, level-only way to match IRs. */
float energyGain (const juce::AudioBuffer<float>& ir);

/** Gain that makes an IR as loud as a plain impulse (a straight wire) for pink noise, as heard
    through the K-weighting of ITU-R BS.1770 loudness meters. Unlike matching energy, a dark cab
    and a bright cab come out sounding equally loud. Returns 0 for a silent IR. */
float loudnessGain (const juce::AudioBuffer<float>& ir, double irSampleRate);

/** Gain in dB of the low cut, bells and high cut at each frequency, as the engine applies them. */
std::vector<float> eqResponseDb (const EngineParams& p, double sampleRate, const std::vector<double>& hz);

/** Response in dB of slots A and B mixed with the engine's blend and polarity (pan is ignored).
    Pass an empty Spectrum for an empty slot. With smoothingOctaves > 0 the power is averaged over
    a band that wide around each frequency, which is how cab IR responses are usually shown. */
std::vector<float> blendedIRDb (const Spectrum& a, const Spectrum& b, const EngineParams& p,
                                const std::vector<double>& hz, double smoothingOctaves);

} // namespace irpaul
