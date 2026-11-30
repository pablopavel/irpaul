#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <limits>
#include <vector>

namespace irpaul
{

/** An exponential (log) sine sweep and the silence played around it. */
struct SweepSpec
{
    double sampleRate = 48000.0;
    double seconds = 6.0;               // longer sweeps push the noise down about 3 dB per doubling
    double levelDb = -12.0;             // peak level of the sweep in dBFS
    double startHz = 20.0, endHz = 20000.0;
    double preSilenceSeconds = 0.5;     // before the sweep
    double postSilenceSeconds = 2.0;    // after it, to catch the cab's tail and measure the noise floor

    int sweepSamples() const { return (int) std::lround (seconds * sampleRate); }
    int preSamples() const   { return (int) std::lround (preSilenceSeconds * sampleRate); }
    int postSamples() const  { return (int) std::lround (postSilenceSeconds * sampleRate); }
    int takeSamples() const  { return preSamples() + sweepSamples() + postSamples(); }
};

/** The sweep alone, with a 20 ms fade in and a 5 ms fade out. */
std::vector<float> makeSweep (const SweepSpec&);

/** What gets played out to the power amp: silence, the sweep, then silence. */
std::vector<float> makeSweepTake (const SweepSpec&);

/** The Farina inverse filter: the sweep reversed, with its level falling 6 dB per octave to undo
    the sweep's pink spectrum. Scaled so that sweep followed by inverse has a gain of 1 (0 dB)
    across the sweep's range, so captured IRs keep their true level. */
std::vector<float> makeInverseSweep (const SweepSpec&);

/** A recorded take run through the inverse sweep. */
struct Deconvolved
{
    std::vector<float> response;
    int zeroDelayIndex = 0;   // where a system with no delay at all would put its first sample
    int peakIndex = 0;        // the direct sound: the largest peak in the first second after zeroDelayIndex
    float peak = 0.0f;        // its absolute level
    double noiseFloorDb = std::numeric_limits<double>::quiet_NaN();   // RMS 0.6 to 1.0 s after the peak, relative
                                                                       // to the peak; NaN if the take ends too soon
    double latencyMs (double sampleRate) const { return 1000.0 * (peakIndex - zeroDelayIndex) / sampleRate; }
};

/** Deconvolves a take that was recorded while makeSweepTake (spec) played. The take must start
    at the same sample as the playback. Distortion from the speaker lands before the direct sound,
    so the peak search skips it. */
Deconvolved deconvolve (const std::vector<float>& take, const SweepSpec& spec);

/** How to cut an IR out of a deconvolved take. */
struct TrimSpec
{
    double lengthMs = 200.0;   // 100 to 200 ms for close mics, 300 to 500 ms for room mics
    double fadeMs = 10.0;      // raised-cosine fade at the end
    double preRollMs = 0.5;    // kept before the peak when trimming at the take's own peak
    bool normalise = true;     // scale the peak to -1 dBFS; turn off to keep levels true across a set
    int startIndex = -1;       // -1 trims at this take's own peak; otherwise a fixed sample, shared by a set
};

/** Where trimming at the take's own peak would start. */
int ownStartIndex (const Deconvolved&, double sampleRate, double preRollMs);

std::vector<float> extractIR (const Deconvolved&, double sampleRate, const TrimSpec&);

/** Writes a mono 24-bit WAV. Returns an empty string on success, or a plain-language error. */
juce::String writeMonoWav (const juce::File& file, const std::vector<float>& samples, double sampleRate);

/** Linear convolution by FFT. */
std::vector<float> fftConvolve (const std::vector<float>& a, const std::vector<float>& b);

} // namespace irpaul
