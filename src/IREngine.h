#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>

namespace irpaul
{

/** Every control the engine responds to, in plain units.
    The plugin fills one of these from its parameters each block. */
struct EngineParams
{
    float blend = 0.0f;          // 0 = slot A only, 1 = slot B only
    float panA = 0.0f;           // -1 left .. +1 right (balance law, centre = unity)
    float panB = 0.0f;
    bool phaseA = false;         // flip polarity of slot A
    bool phaseB = false;
    float lowCutHz = 20.0f;      // at or below lowCutOffHz the filter is bypassed
    float highCutHz = 20000.0f;  // at or above highCutOffHz the filter is bypassed
    float bell1Hz = 180.0f, bell1Db = 0.0f, bell1Q = 1.0f;
    float bell2Hz = 3200.0f, bell2Db = 0.0f, bell2Q = 1.3f;
    float mix = 1.0f;            // 0 = dry DI, 1 = fully through the cab
    float outputDb = 0.0f;
};

constexpr float lowCutOffHz = 20.0f;
constexpr float highCutOffHz = 20000.0f;

/** The engine's tone filters, in processing order. */
enum FilterIndex { lowCutFilter, bell1Filter, bell2Filter, highCutFilter, numFilters };

/** Biquad coefficients for each tone filter and whether it is switched in.
    The engine and the response screen both use this, so the screen draws what you hear. */
struct FilterSet
{
    std::array<std::array<float, 6>, numFilters> coeffs {};
    std::array<bool, numFilters> active {};
};

FilterSet makeFilters (const EngineParams& p, double sampleRate);

/** Two-slot cabinet IR engine: mono in, stereo out, zero latency.

    Signal flow:
      in -> [conv A * polarity * (1-blend), panned] + [conv B * polarity * blend, panned]
         -> low cut -> bell 1 -> bell 2 -> high cut -> dry/wet mix -> output gain

    Threading: prepare/reset/process run on the audio thread. loadIR and clearIR may be
    called from any other thread; the convolution swaps the new IR in with a short crossfade. */
class IREngine
{
public:
    static constexpr int numSlots = 2;
    static constexpr double maxIRSeconds = 2.0;
    // The convolution works in pieces of at most this size, whatever block size the host promises:
    // JUCE sizes its zero-latency FFT by the promise, so a host promising 8192 (AirDAW) made every
    // small block cost a 16384-point FFT and the plugin could not keep up.
    static constexpr int maxChunk = 256;

    IREngine();

    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void setParams (const EngineParams& p) { params = p; }

    /** Processes n samples. `in` may point at the same memory as outL. */
    void process (const float* in, float* outL, float* outR, int n);

    /** Loads a mono IR at its own sample rate, scaled by `gain`. The engine resamples it to the
        session rate. The caller picks the gain (see loudnessGain) so IRs sit at similar levels. */
    void loadIR (int slot, juce::AudioBuffer<float>&& ir, double irSampleRate, float gain);
    void clearIR (int slot);

    bool hasIR (int slot) const { return loaded[(size_t) slot].load(); }
    int currentIRSize (int slot) const { return conv[(size_t) slot].getCurrentIRSize(); }
    double getSampleRate() const { return sampleRate; }

private:
    void processChunk (const float* in, float* outL, float* outR, int n);
    void updateFilters();

    std::array<juce::dsp::Convolution, numSlots> conv;
    std::array<std::atomic<bool>, numSlots> loaded {};

    EngineParams params;
    double sampleRate = 48000.0;
    int maxBlock = 512;

    juce::AudioBuffer<float> scratch;   // channels: dry copy, slot A, slot B

    std::array<std::array<juce::dsp::IIR::Filter<float>, numFilters>, 2> filters;
    std::array<bool, numFilters> filterActive {};
    std::array<float, 10> lastFilterSettings {};

    juce::SmoothedValue<float> gainA, gainB, panLA, panRA, panLB, panRB, wetGain, dryGain, outGain;
};

} // namespace irpaul
