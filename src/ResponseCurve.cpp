#include "ResponseCurve.h"

namespace irpaul
{

std::vector<double> logFrequencies (int n, double loHz, double hiHz)
{
    std::vector<double> hz ((size_t) juce::jmax (0, n));
    for (int i = 0; i < n; ++i)
        hz[(size_t) i] = loHz * std::pow (hiHz / loHz, n > 1 ? (double) i / (n - 1) : 0.0);
    return hz;
}

const std::vector<double>& responseFrequencies()
{
    static const std::vector<double> hz = logFrequencies (1024, responseLowHz, responseHighHz);
    return hz;
}

float energyGain (const juce::AudioBuffer<float>& ir)
{
    double energy = 0.0;
    for (int i = 0; ir.getNumChannels() > 0 && i < ir.getNumSamples(); ++i)
        energy += (double) ir.getSample (0, i) * ir.getSample (0, i);
    return energy > 0.0 ? (float) (1.0 / std::sqrt (energy)) : 0.0f;
}

float loudnessGain (const juce::AudioBuffer<float>& ir, double irSampleRate)
{
    // Pink noise has equal power per octave, so averaging over log-spaced frequencies weights it right.
    static const std::vector<double> hz = logFrequencies (256, 20.0, 20000.0);

    // K-weighting (ITU-R BS.1770): a +4 dB shelf above about 1.7 kHz and a gentle high pass near
    // 38 Hz. Designed at a high rate so the digital filters match the analogue curve up to 20 kHz.
    static const std::vector<double> weight = [] {
        constexpr double rate = 192000.0;
        using C = juce::dsp::IIR::Coefficients<double>;
        const auto shelf = C::makeHighShelf (rate, 1681.974450955533, 0.7071752369554196,
                                             juce::Decibels::decibelsToGain (3.999843853973347));
        const auto highPass = C::makeHighPass (rate, 38.13547087602444, 0.5003270373238773);
        std::vector<double> w (hz.size());
        for (size_t i = 0; i < hz.size(); ++i)
        {
            const double m = shelf->getMagnitudeForFrequency (hz[i], rate) * highPass->getMagnitudeForFrequency (hz[i], rate);
            w[i] = m * m;
        }
        return w;
    }();

    const auto response = irSpectrum (ir, irSampleRate, hz, 1.0);
    if (response.empty())
        return 0.0f;

    double heard = 0.0, reference = 0.0;
    for (size_t i = 0; i < hz.size(); ++i)
    {
        heard += std::norm (response[i]) * weight[i];
        reference += weight[i];
    }
    return heard > 0.0 ? (float) std::sqrt (reference / heard) : 0.0f;
}

Spectrum irSpectrum (const juce::AudioBuffer<float>& ir, double irSampleRate, const std::vector<double>& hz, double gain)
{
    const int len = ir.getNumSamples();
    if (len == 0 || ir.getNumChannels() == 0 || irSampleRate <= 0.0)
        return {};

    const float* x = ir.getReadPointer (0);
    double energy = 0.0;
    for (int i = 0; i < len; ++i)
        energy += (double) x[i] * x[i];
    if (energy <= 0.0)
        return {};

    // Zero-padding to at least 4x the IR keeps the phase turning slowly from one FFT bin to the
    // next, so interpolating between bins stays accurate. That matters when two slots with
    // different timing are summed. The minimum size keeps the bins fine at low frequencies.
    int order = 15;
    while ((1 << order) < 4 * len)
        ++order;
    const int size = 1 << order;

    std::vector<float> data ((size_t) size * 2, 0.0f);
    std::copy (x, x + len, data.begin());
    juce::dsp::FFT (order).performRealOnlyForwardTransform (data.data(), true);

    const double scale = gain;
    Spectrum out (hz.size());
    for (size_t i = 0; i < hz.size(); ++i)
    {
        if (hz[i] >= irSampleRate * 0.5)
            continue;
        const double pos = hz[i] * size / irSampleRate;
        const auto bin = (size_t) pos;
        const double t = pos - (double) bin;
        const std::complex<double> lo { data[2 * bin], data[2 * bin + 1] }, hi { data[2 * bin + 2], data[2 * bin + 3] };
        out[i] = (lo + (hi - lo) * t) * scale;
    }
    return out;
}

std::vector<float> eqResponseDb (const EngineParams& p, double sampleRate, const std::vector<double>& hz)
{
    const auto set = makeFilters (p, sampleRate);
    std::vector<double> gain (hz.size(), 1.0);
    for (int f = 0; f < numFilters; ++f)
    {
        if (! set.active[(size_t) f])
            continue;
        const juce::dsp::IIR::Coefficients<float> c (set.coeffs[(size_t) f]);
        for (size_t i = 0; i < hz.size(); ++i)
            gain[i] *= c.getMagnitudeForFrequency (juce::jmin (hz[i], sampleRate * 0.4999), sampleRate);
    }

    std::vector<float> db (hz.size());
    for (size_t i = 0; i < hz.size(); ++i)
        db[i] = (float) (20.0 * std::log10 (juce::jmax (gain[i], 1e-9)));
    return db;
}

std::vector<float> blendedIRDb (const Spectrum& a, const Spectrum& b, const EngineParams& p,
                                const std::vector<double>& hz, double smoothingOctaves)
{
    const size_t n = hz.size();
    const double ga = (1.0 - p.blend) * (p.phaseA ? -1.0 : 1.0);
    const double gb = p.blend * (p.phaseB ? -1.0 : 1.0);

    std::vector<double> power (n);
    for (size_t i = 0; i < n; ++i)
    {
        std::complex<double> h;
        if (a.size() == n) h += ga * a[i];
        if (b.size() == n) h += gb * b[i];
        power[i] = std::norm (h);
    }

    if (smoothingOctaves > 0.0 && n > 1)
    {
        std::vector<double> sum (n + 1, 0.0);
        for (size_t i = 0; i < n; ++i)
            sum[i + 1] = sum[i] + power[i];

        const double half = smoothingOctaves * 0.5;
        std::vector<double> smoothed (n);
        for (size_t i = 0, lo = 0, hi = 0; i < n; ++i)
        {
            while (std::log2 (hz[i] / hz[lo]) > half) ++lo;
            if (hi < i) hi = i;
            while (hi + 1 < n && std::log2 (hz[hi + 1] / hz[i]) <= half) ++hi;
            smoothed[i] = (sum[hi + 1] - sum[lo]) / (double) (hi + 1 - lo);
        }
        power = std::move (smoothed);
    }

    std::vector<float> db (n);
    for (size_t i = 0; i < n; ++i)
        db[i] = (float) (10.0 * std::log10 (juce::jmax (power[i], 1e-20)));
    return db;
}

} // namespace irpaul
