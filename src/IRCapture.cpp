#include "IRCapture.h"
#include <complex>

namespace irpaul
{

namespace
{
    constexpr double pi = juce::MathConstants<double>::pi;

    // Sweep rate constant: the frequency rises by a factor of e every `rate` seconds.
    double sweepRate (const SweepSpec& s) { return s.seconds / std::log (s.endHz / s.startHz); }

    std::complex<double> dftAt (const std::vector<float>& x, double hz, double sampleRate)
    {
        std::complex<double> acc, w = 1.0;
        const std::complex<double> step = std::polar (1.0, -2.0 * pi * hz / sampleRate);
        for (size_t n = 0; n < x.size(); ++n)
        {
            acc += (double) x[n] * w;
            w *= step;
            if ((n & 1023) == 1023) w /= std::abs (w);   // keep the rotating phasor on the unit circle
        }
        return acc;
    }
}

std::vector<float> makeSweep (const SweepSpec& s)
{
    const int n = s.sweepSamples();
    const double rate = sweepRate (s), amp = juce::Decibels::decibelsToGain (s.levelDb);
    const int fadeIn = (int) std::lround (0.02 * s.sampleRate), fadeOut = (int) std::lround (0.005 * s.sampleRate);

    std::vector<float> out ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / s.sampleRate;
        double env = 1.0;
        if (i < fadeIn)           env = 0.5 - 0.5 * std::cos (pi * i / fadeIn);
        else if (i > n - fadeOut) env = 0.5 - 0.5 * std::cos (pi * (n - i) / fadeOut);
        out[(size_t) i] = (float) (amp * env * std::sin (2.0 * pi * s.startHz * rate * (std::exp (t / rate) - 1.0)));
    }
    return out;
}

std::vector<float> makeSweepTake (const SweepSpec& s)
{
    std::vector<float> take ((size_t) s.takeSamples(), 0.0f);
    const auto sweep = makeSweep (s);
    std::copy (sweep.begin(), sweep.end(), take.begin() + s.preSamples());
    return take;
}

std::vector<float> makeInverseSweep (const SweepSpec& s)
{
    const auto sweep = makeSweep (s);
    const int n = (int) sweep.size();
    const double rate = sweepRate (s);

    std::vector<float> inv ((size_t) n);
    for (int i = 0; i < n; ++i)
        inv[(size_t) i] = (float) (sweep[(size_t) (n - 1 - i)] * std::exp (-(i / s.sampleRate) / rate));

    // Scale so that sweep then inverse has unity gain, measured at 1 kHz in the middle of the band.
    const double g = std::abs (dftAt (sweep, 1000.0, s.sampleRate) * dftAt (inv, 1000.0, s.sampleRate));
    if (g > 0.0)
        for (auto& v : inv)
            v = (float) (v / g);
    return inv;
}

namespace
{
    // In-place radix-2 FFT in double precision. A take is seconds long, and single-precision FFT
    // rounding would leave a false noise floor around -75 dB under the IR.
    void fftInPlace (std::vector<std::complex<double>>& a, bool inverse)
    {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; (j & bit) != 0; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap (a[i], a[j]);
        }

        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double angle = (inverse ? 2.0 : -2.0) * pi / (double) len;
            const auto step = std::polar (1.0, angle);
            const size_t half = len / 2;
            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> w = 1.0;
                for (size_t j = 0; j < half; ++j)
                {
                    const auto u = a[i + j], v = a[i + j + half] * w;
                    a[i + j] = u + v;
                    a[i + j + half] = u - v;
                    // Recompute the twiddle exactly now and then so rounding can't build up.
                    w = ((j + 1) & 63) == 0 ? std::polar (1.0, angle * (double) (j + 1)) : w * step;
                }
            }
        }

        if (inverse)
            for (auto& x : a)
                x /= (double) n;
    }
}

std::vector<float> fftConvolve (const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.empty() || b.empty())
        return {};

    const size_t outLen = a.size() + b.size() - 1;
    size_t n = 2;
    while (n < outLen)
        n <<= 1;

    // Both real inputs go through one complex FFT, as the real and imaginary parts.
    std::vector<std::complex<double>> z (n);
    for (size_t i = 0; i < a.size(); ++i) z[i].real (a[i]);
    for (size_t i = 0; i < b.size(); ++i) z[i].imag (b[i]);
    fftInPlace (z, false);

    // Split the two spectra apart and multiply them. The product of two real signals' spectra
    // is conjugate-symmetric, so only half needs working out.
    for (size_t k = 0; k <= n / 2; ++k)
    {
        const auto zk = z[k], znk = std::conj (z[(n - k) % n]);
        const auto ak = 0.5 * (zk + znk);
        const auto bk = std::complex<double> (0.0, -0.5) * (zk - znk);
        const auto c = ak * bk;
        z[k] = c;
        z[(n - k) % n] = std::conj (c);
    }

    fftInPlace (z, true);
    std::vector<float> out (outLen);
    for (size_t i = 0; i < outLen; ++i)
        out[i] = (float) z[i].real();
    return out;
}

Deconvolved deconvolve (const std::vector<float>& take, const SweepSpec& spec)
{
    Deconvolved d;
    const auto inv = makeInverseSweep (spec);
    d.response = fftConvolve (take, inv);
    d.zeroDelayIndex = spec.preSamples() + (int) inv.size() - 1;

    const int total = (int) d.response.size();
    const int searchEnd = juce::jmin (total, d.zeroDelayIndex + (int) spec.sampleRate);
    d.peakIndex = juce::jlimit (0, juce::jmax (0, total - 1), d.zeroDelayIndex);
    for (int i = juce::jmax (0, d.zeroDelayIndex); i < searchEnd; ++i)
        if (std::abs (d.response[(size_t) i]) > d.peak)
        {
            d.peak = std::abs (d.response[(size_t) i]);
            d.peakIndex = i;
        }

    // Noise floor: the response 0.6 to 1.0 s after the peak, where a cab IR has died away. It only
    // counts while the whole inverse sweep still overlaps the take, i.e. up to the take's last sample.
    const int from = d.peakIndex + (int) std::lround (0.6 * spec.sampleRate);
    const int to = d.peakIndex + (int) std::lround (1.0 * spec.sampleRate);
    if (d.peak > 0.0f && to <= (int) take.size())
    {
        double sum = 0.0;
        for (int i = from; i < to; ++i)
            sum += (double) d.response[(size_t) i] * d.response[(size_t) i];
        d.noiseFloorDb = 20.0 * std::log10 (std::sqrt (sum / (to - from)) / d.peak + 1e-12);
    }
    return d;
}

int ownStartIndex (const Deconvolved& d, double sampleRate, double preRollMs)
{
    return juce::jmax (0, d.peakIndex - (int) std::lround (preRollMs * sampleRate / 1000.0));
}

std::vector<float> extractIR (const Deconvolved& d, double sampleRate, const TrimSpec& t)
{
    const int start = t.startIndex >= 0 ? t.startIndex : ownStartIndex (d, sampleRate, t.preRollMs);
    const int n = juce::jmax (1, (int) std::lround (t.lengthMs * sampleRate / 1000.0));

    std::vector<float> ir ((size_t) n, 0.0f);
    for (int i = 0; i < n && start + i < (int) d.response.size(); ++i)
        ir[(size_t) i] = d.response[(size_t) (start + i)];

    const int fade = juce::jmin (n, (int) std::lround (t.fadeMs * sampleRate / 1000.0));
    for (int i = 0; i < fade; ++i)
        ir[(size_t) (n - 1 - i)] *= (float) (0.5 - 0.5 * std::cos (pi * i / fade));

    if (t.normalise)
    {
        float peak = 0.0f;
        for (auto v : ir) peak = juce::jmax (peak, std::abs (v));
        if (peak > 0.0f)
            for (auto& v : ir) v *= juce::Decibels::decibelsToGain (-1.0f) / peak;
    }
    return ir;
}

juce::String writeMonoWav (const juce::File& file, const std::vector<float>& samples, double sampleRate)
{
    if (! file.getParentDirectory().createDirectory())
        return "Couldn't create the folder " + file.getParentDirectory().getFullPathName() + ".";

    const auto temp = file.getSiblingFile (file.getFileNameWithoutExtension() + ".part");
    temp.deleteFile();
    {
        std::unique_ptr<juce::OutputStream> out (temp.createOutputStream().release());
        if (out == nullptr)
            return "Couldn't write to " + file.getFullPathName() + ".";

        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (sampleRate)
                                                                                .withNumChannels (1)
                                                                                .withBitsPerSample (24));
        if (writer == nullptr)
            return "Couldn't write a WAV file at that sample rate.";

        const float* channels[] = { samples.data() };
        if (! writer->writeFromFloatArrays (channels, 1, (int) samples.size()))
            return "Couldn't write to " + file.getFullPathName() + ".";
    }

    if (! temp.moveFileTo (file))
    {
        temp.deleteFile();
        return "Couldn't save " + file.getFullPathName() + ".";
    }
    return {};
}

} // namespace irpaul
