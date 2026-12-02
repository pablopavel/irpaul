#include "IREngine.h"

namespace irpaul
{

namespace
{
    // Zero-latency convolution with a 256-sample uniform head; the longer tail is processed in
    // bigger partitions, which keeps CPU low for room IRs up to the 2 s limit.
    juce::dsp::Convolution makeConvolution() { return juce::dsp::Convolution (juce::dsp::Convolution::NonUniform { 256 }); }

    float balanceLeft (float pan)  { return pan <= 0.0f ? 1.0f : 1.0f - pan; }
    float balanceRight (float pan) { return pan >= 0.0f ? 1.0f : 1.0f + pan; }
}

IREngine::IREngine()
    : conv { makeConvolution(), makeConvolution() }
{
    for (auto& l : loaded)
        l.store (false);
}

void IREngine::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = juce::jlimit (1, maxChunk, maxBlockSize);

    juce::dsp::ProcessSpec monoSpec { sampleRate, (juce::uint32) maxBlock, 1 };
    for (auto& c : conv)
        c.prepare (monoSpec);

    scratch.setSize (3, maxBlock, false, true, false);

    for (auto& channel : filters)
        for (auto& f : channel)
        {
            f.coefficients = new juce::dsp::IIR::Coefficients<float> (1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
            f.prepare (monoSpec);
        }

    for (auto* s : { &gainA, &gainB, &panLA, &panRA, &panLB, &panRB, &wetGain, &dryGain, &outGain })
        s->reset (sampleRate, 0.02);

    lastFilterSettings.fill (-1.0f);
    reset();
}

void IREngine::reset()
{
    for (auto& c : conv)
        c.reset();
    for (auto& channel : filters)
        for (auto& f : channel)
            f.reset();

    // Jump straight to the current settings so a fresh start doesn't fade in.
    const auto p = params;
    const bool hasA = hasIR (0), hasB = hasIR (1), any = hasA || hasB;
    gainA.setCurrentAndTargetValue (hasA ? (1.0f - p.blend) * (p.phaseA ? -1.0f : 1.0f) : 0.0f);
    gainB.setCurrentAndTargetValue (hasB ? p.blend * (p.phaseB ? -1.0f : 1.0f) : 0.0f);
    panLA.setCurrentAndTargetValue (balanceLeft (p.panA));
    panRA.setCurrentAndTargetValue (balanceRight (p.panA));
    panLB.setCurrentAndTargetValue (balanceLeft (p.panB));
    panRB.setCurrentAndTargetValue (balanceRight (p.panB));
    wetGain.setCurrentAndTargetValue (any ? p.mix : 0.0f);
    dryGain.setCurrentAndTargetValue (any ? 1.0f - p.mix : 1.0f);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (p.outputDb));
    lastFilterSettings.fill (-1.0f);
    updateFilters();
}

void IREngine::loadIR (int slot, juce::AudioBuffer<float>&& ir, double irSampleRate, float gain)
{
    jassert (slot >= 0 && slot < numSlots);
    jassert (ir.getNumChannels() == 1 && ir.getNumSamples() > 0);

    const int maxSamples = (int) std::ceil (maxIRSeconds * irSampleRate);
    if (ir.getNumSamples() > maxSamples)
        ir.setSize (1, maxSamples, true, false, false);

    double energy = 0.0;
    for (int i = 0; i < ir.getNumSamples(); ++i)
        energy += (double) ir.getSample (0, i) * ir.getSample (0, i);

    ir.applyGain (gain);
    energy *= (double) gain * gain;

    // No trimming: leading samples carry the timing that keeps a multi-mic set phase-aligned.
    conv[(size_t) slot].loadImpulseResponse (std::move (ir), irSampleRate,
                                             juce::dsp::Convolution::Stereo::no,
                                             juce::dsp::Convolution::Trim::no,
                                             juce::dsp::Convolution::Normalise::no);
    loaded[(size_t) slot].store (energy > 0.0);
}

void IREngine::clearIR (int slot)
{
    loaded[(size_t) slot].store (false);
}

void IREngine::updateFilters()
{
    const auto& p = params;
    const std::array<float, 10> settings { p.lowCutHz, p.highCutHz, p.bell1Hz, p.bell1Db, p.bell1Q,
                                           p.bell2Hz, p.bell2Db, p.bell2Q, (float) sampleRate, 0.0f };
    if (settings == lastFilterSettings)
        return;
    lastFilterSettings = settings;

    const auto set = makeFilters (p, sampleRate);
    filterActive = set.active;
    for (auto& channel : filters)
        for (int f = 0; f < numFilters; ++f)
            *channel[(size_t) f].coefficients = set.coeffs[(size_t) f];
}

FilterSet makeFilters (const EngineParams& p, double sampleRate)
{
    using AC = juce::dsp::IIR::ArrayCoefficients<float>;
    const float nyquistLimit = (float) sampleRate * 0.45f;
    auto clampHz = [nyquistLimit] (float hz) { return juce::jlimit (10.0f, nyquistLimit, hz); };

    FilterSet s;
    s.active[lowCutFilter] = p.lowCutHz > lowCutOffHz + 0.5f;
    s.active[highCutFilter] = p.highCutHz < highCutOffHz - 1.0f && p.highCutHz < nyquistLimit;
    s.active[bell1Filter] = std::abs (p.bell1Db) > 0.01f;
    s.active[bell2Filter] = std::abs (p.bell2Db) > 0.01f;

    s.coeffs[lowCutFilter] = AC::makeHighPass (sampleRate, clampHz (p.lowCutHz), 0.7071f);
    s.coeffs[highCutFilter] = AC::makeLowPass (sampleRate, clampHz (p.highCutHz), 0.7071f);
    s.coeffs[bell1Filter] = AC::makePeakFilter (sampleRate, clampHz (p.bell1Hz), juce::jmax (0.1f, p.bell1Q),
                                                juce::Decibels::decibelsToGain (p.bell1Db));
    s.coeffs[bell2Filter] = AC::makePeakFilter (sampleRate, clampHz (p.bell2Hz), juce::jmax (0.1f, p.bell2Q),
                                                juce::Decibels::decibelsToGain (p.bell2Db));
    return s;
}

void IREngine::process (const float* in, float* outL, float* outR, int n)
{
    updateFilters();

    for (int start = 0; start < n;)
    {
        const int len = juce::jmin (maxBlock, n - start);
        processChunk (in + start, outL + start, outR + start, len);
        start += len;
    }
}

void IREngine::processChunk (const float* in, float* outL, float* outR, int n)
{
    const auto& p = params;
    const bool hasA = hasIR (0), hasB = hasIR (1);

    gainA.setTargetValue (hasA ? (1.0f - p.blend) * (p.phaseA ? -1.0f : 1.0f) : 0.0f);
    gainB.setTargetValue (hasB ? p.blend * (p.phaseB ? -1.0f : 1.0f) : 0.0f);
    panLA.setTargetValue (balanceLeft (p.panA));
    panRA.setTargetValue (balanceRight (p.panA));
    panLB.setTargetValue (balanceLeft (p.panB));
    panRB.setTargetValue (balanceRight (p.panB));
    // With no IR in either slot the plugin passes the DI through instead of going silent.
    wetGain.setTargetValue (hasA || hasB ? p.mix : 0.0f);
    dryGain.setTargetValue (hasA || hasB ? 1.0f - p.mix : 1.0f);
    outGain.setTargetValue (juce::Decibels::decibelsToGain (p.outputDb));

    auto* dry = scratch.getWritePointer (0);
    auto* wetA = scratch.getWritePointer (1);
    auto* wetB = scratch.getWritePointer (2);
    juce::FloatVectorOperations::copy (dry, in, n);

    for (int s = 0; s < numSlots; ++s)
    {
        float* dest = s == 0 ? wetA : wetB;
        const float* src[] = { dry };
        float* dst[] = { dest };
        juce::dsp::AudioBlock<const float> inBlock (src, 1, (size_t) n);
        juce::dsp::AudioBlock<float> outBlock (dst, 1, (size_t) n);
        conv[(size_t) s].process (juce::dsp::ProcessContextNonReplacing<float> (inBlock, outBlock));
    }

    for (int i = 0; i < n; ++i)
    {
        const float a = wetA[i] * gainA.getNextValue();
        const float b = wetB[i] * gainB.getNextValue();
        outL[i] = a * panLA.getNextValue() + b * panLB.getNextValue();
        outR[i] = a * panRA.getNextValue() + b * panRB.getNextValue();
    }

    float* outs[] = { outL, outR };
    for (int ch = 0; ch < 2; ++ch)
        for (int f = 0; f < numFilters; ++f)
            if (filterActive[(size_t) f])
            {
                auto& filter = filters[(size_t) ch][(size_t) f];
                for (int i = 0; i < n; ++i)
                    outs[ch][i] = filter.processSample (outs[ch][i]);
            }

    for (int i = 0; i < n; ++i)
    {
        const float w = wetGain.getNextValue(), d = dryGain.getNextValue() * dry[i], g = outGain.getNextValue();
        outL[i] = (outL[i] * w + d) * g;
        outR[i] = (outR[i] * w + d) * g;
    }
}

} // namespace irpaul
