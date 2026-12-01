// IRPaul engine tests. Each test feeds a known signal through IREngine and compares the
// result with a direct, sample-by-sample calculation of what the output should be.

#include "IREngine.h"
#include "IRFile.h"
#include "IRLibrary.h"
#include "IRTools.h"
#include "ResponseCurve.h"
#include "IRCapture.h"

#include <cstdio>
#include <functional>
#include <vector>

using namespace irpaul;

namespace
{
int failures = 0;

#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("    FAIL line %d: ", __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

constexpr double sr = 48000.0;
constexpr int block = 256;

std::vector<float> noise (int n, juce::uint32 seed)
{
    juce::Random r ((juce::int64) seed);
    std::vector<float> v ((size_t) n);
    for (auto& x : v) x = r.nextFloat() * 2.0f - 1.0f;
    return v;
}

std::vector<float> sine (int n, double hz, float amp = 0.5f)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sr);
    return v;
}

std::vector<float> convolveDirect (const std::vector<float>& x, const std::vector<float>& h)
{
    std::vector<float> y (x.size(), 0.0f);
    for (size_t n = 0; n < x.size(); ++n)
    {
        double acc = 0.0;
        for (size_t k = 0; k < h.size() && k <= n; ++k) acc += (double) h[k] * x[n - k];
        y[n] = (float) acc;
    }
    return y;
}

std::vector<float> unitEnergy (std::vector<float> h)
{
    double e = 0.0;
    for (auto v : h) e += (double) v * v;
    for (auto& v : h) v = (float) (v / std::sqrt (e));
    return h;
}

juce::AudioBuffer<float> toBuffer (const std::vector<float>& v)
{
    juce::AudioBuffer<float> b (1, (int) v.size());
    for (size_t i = 0; i < v.size(); ++i) b.setSample (0, (int) i, v[i]);
    return b;
}

struct Rig
{
    IREngine engine;
    EngineParams params;

    Rig() { engine.setParams (params); engine.prepare (sr, block); }

    void set (std::function<void (EngineParams&)> f) { f (params); engine.setParams (params); engine.reset(); }

    // Feeds silence until each newly loaded IR is in use and its 50 ms crossfade has finished.
    void load (int slot, const std::vector<float>& h, double rate = sr, int expectedSize = -1)
    {
        engine.loadIR (slot, toBuffer (h), rate, energyGain (toBuffer (h)));
        const int want = expectedSize > 0 ? expectedSize : (int) h.size();
        std::vector<float> z (block, 0.0f), l (block), r (block);
        for (int tries = 0; tries < 2000 && std::abs (engine.currentIRSize (slot) - want) > 2; ++tries)
        {
            engine.process (z.data(), l.data(), r.data(), block);
            juce::Thread::sleep (1);
        }
        for (int i = 0; i < (int) (0.2 * sr) / block; ++i)
            engine.process (z.data(), l.data(), r.data(), block);
        engine.reset();
    }

    std::pair<std::vector<float>, std::vector<float>> run (const std::vector<float>& x)
    {
        std::vector<float> l (x.size()), r (x.size());
        for (size_t s = 0; s < x.size(); s += block)
        {
            const int n = (int) std::min ((size_t) block, x.size() - s);
            engine.process (x.data() + s, l.data() + s, r.data() + s, n);
        }
        return { l, r };
    }
};

float maxError (const std::vector<float>& a, const std::vector<float>& b, size_t from = 0)
{
    float m = 0.0f;
    for (size_t i = from; i < std::min (a.size(), b.size()); ++i) m = std::max (m, std::abs (a[i] - b[i]));
    return m;
}

float rms (const std::vector<float>& v, size_t from)
{
    double a = 0.0;
    for (size_t i = from; i < v.size(); ++i) a += (double) v[i] * v[i];
    return (float) std::sqrt (a / (double) (v.size() - from));
}

void test (const char* name, std::function<void()> body)
{
    const int before = failures;
    body();
    std::printf ("%s %s\n", failures == before ? "ok  " : "FAIL", name);
}
} // namespace

int main()
{
    const auto x = noise (24000, 1);
    const auto cab = noise (2400, 7);           // a 50 ms noise burst stands in for a cab IR
    std::vector<float> cabIR (cab.size());
    for (size_t i = 0; i < cab.size(); ++i) cabIR[i] = cab[i] * (float) std::exp (-(double) i / 300.0);

    test ("matches direct convolution with zero latency", [&] {
        Rig rig; rig.load (0, cabIR);
        auto [l, r] = rig.run (x);
        const auto want = convolveDirect (x, unitEnergy (cabIR));
        CHECK (maxError (l, want) < 1e-3f, "left max error %g", maxError (l, want));
        CHECK (maxError (r, want) < 1e-3f, "right max error %g", maxError (r, want));
    });

    test ("long room IR adds no echoes of its own", [&] {
        // A 1.8 s IR with a few far-apart reflections exercises the long-tail partitions of the
        // convolution. Any energy that is not in the IR itself would show up as a stray echo.
        std::vector<float> room ((size_t) (1.8 * sr), 0.0f);
        const std::pair<int, float> taps[] = { { 0, 1.0f }, { 37, -0.4f }, { 900, 0.2f }, { 14400, 0.08f },
                                               { 40000, -0.03f }, { 86000, 0.01f } };
        for (auto [i, v] : taps) room[(size_t) i] = v;
        const auto h = unitEnergy (room);

        Rig rig; rig.load (0, room);
        std::vector<float> click ((size_t) (2.0 * sr), 0.0f);
        click[0] = 1.0f;
        auto [l, r] = rig.run (click);
        CHECK (maxError (l, std::vector<float> (h.begin(), h.end())) < 1e-4f, "impulse error %g", maxError (l, h));

        float stray = 0.0f;   // largest output where the IR is silent
        for (size_t i = 0; i < l.size(); ++i)
            if (i >= h.size() || std::abs (h[i]) < 1e-30f) stray = std::max (stray, std::abs (l[i]));
        CHECK (juce::Decibels::gainToDecibels (stray) < -90.0f, "stray energy at %.1f dB", juce::Decibels::gainToDecibels (stray));

        // Noise through the same IR with uneven host block sizes, as some DAWs send.
        Rig rig2; rig2.load (0, room);
        const auto in = noise ((int) (2.2 * sr), 3);
        std::vector<float> l2 (in.size()), r2 (in.size());
        const int sizes[] = { 256, 17, 1, 200, 64, 255, 128 };
        for (size_t s = 0, k = 0; s < in.size(); ++k)
        {
            const int n = (int) std::min ((size_t) sizes[k % 7], in.size() - s);
            rig2.engine.process (in.data() + s, l2.data() + s, r2.data() + s, n);
            s += (size_t) n;
        }
        std::vector<float> want (in.size(), 0.0f);
        for (auto [i, v] : taps)
        {
            juce::ignoreUnused (v);
            for (size_t n = (size_t) i; n < in.size(); ++n) want[n] += h[(size_t) i] * in[n - (size_t) i];
        }
        CHECK (maxError (l2, want) < 1e-3f, "noise error %g", maxError (l2, want));
    });

    test ("passes the DI through when no IR is loaded", [&] {
        Rig rig;
        auto [l, r] = rig.run (x);
        CHECK (maxError (l, x) < 1e-6f && maxError (r, x) < 1e-6f, "error %g", maxError (l, x));
    });

    test ("blend mixes slot A and slot B linearly", [&] {
        std::vector<float> impulse (64, 0.0f), delayed (64, 0.0f);
        impulse[0] = 1.0f; delayed[10] = 1.0f;
        Rig rig; rig.set ([] (auto& p) { p.blend = 0.5f; });
        rig.load (0, impulse); rig.load (1, delayed);
        auto [l, r] = rig.run (x);
        std::vector<float> want (x.size());
        for (size_t i = 0; i < x.size(); ++i) want[i] = 0.5f * x[i] + (i >= 10 ? 0.5f * x[i - 10] : 0.0f);
        CHECK (maxError (l, want) < 1e-4f, "error %g", maxError (l, want));
    });

    test ("phase flip inverts the slot", [&] {
        std::vector<float> impulse (64, 0.0f); impulse[0] = 1.0f;
        Rig rig; rig.set ([] (auto& p) { p.blend = 1.0f; p.phaseB = true; });
        rig.load (1, impulse);
        auto [l, r] = rig.run (x);
        std::vector<float> want (x.size());
        for (size_t i = 0; i < x.size(); ++i) want[i] = -x[i];
        CHECK (maxError (l, want) < 1e-4f, "error %g", maxError (l, want));
    });

    test ("hard-left pan silences the right channel", [&] {
        Rig rig; rig.set ([] (auto& p) { p.panA = -1.0f; });
        rig.load (0, cabIR);
        auto [l, r] = rig.run (x);
        CHECK (rms (r, 0) < 1e-6f, "right rms %g", rms (r, 0));
        CHECK (rms (l, 0) > 0.1f, "left rms %g", rms (l, 0));
    });

    test ("mix at 0 returns the dry DI", [&] {
        Rig rig; rig.set ([] (auto& p) { p.mix = 0.0f; });
        rig.load (0, cabIR);
        auto [l, r] = rig.run (x);
        CHECK (maxError (l, x) < 1e-5f, "error %g", maxError (l, x));
    });

    test ("output gain of -6 dB halves the level", [&] {
        std::vector<float> impulse (64, 0.0f); impulse[0] = 1.0f;
        Rig rig; rig.set ([] (auto& p) { p.outputDb = -6.0206f; });
        rig.load (0, impulse);
        auto [l, r] = rig.run (x);
        std::vector<float> want (x.size());
        for (size_t i = 0; i < x.size(); ++i) want[i] = 0.5f * x[i];
        CHECK (maxError (l, want) < 1e-4f, "error %g", maxError (l, want));
    });

    test ("low cut at 200 Hz removes 50 Hz and keeps 1 kHz", [&] {
        std::vector<float> impulse (64, 0.0f); impulse[0] = 1.0f;
        for (double hz : { 50.0, 1000.0 })
        {
            Rig rig; rig.set ([] (auto& p) { p.lowCutHz = 200.0f; });
            rig.load (0, impulse);
            const auto in = sine (48000, hz);
            auto [l, r] = rig.run (in);
            const float db = juce::Decibels::gainToDecibels (rms (l, 24000) / rms (in, 24000));
            if (hz < 100.0) CHECK (db < -20.0f, "50 Hz only down %.1f dB", db);
            else            CHECK (std::abs (db) < 0.5f, "1 kHz changed by %.2f dB", db);
        }
    });

    test ("high cut at 5 kHz removes 15 kHz", [&] {
        std::vector<float> impulse (64, 0.0f); impulse[0] = 1.0f;
        Rig rig; rig.set ([] (auto& p) { p.highCutHz = 5000.0f; });
        rig.load (0, impulse);
        const auto in = sine (48000, 15000.0);
        auto [l, r] = rig.run (in);
        const float db = juce::Decibels::gainToDecibels (rms (l, 24000) / rms (in, 24000));
        CHECK (db < -15.0f, "15 kHz only down %.1f dB", db);
    });

    test ("presence bell adds +6 dB at its centre", [&] {
        std::vector<float> impulse (64, 0.0f); impulse[0] = 1.0f;
        Rig rig; rig.set ([] (auto& p) { p.bell2Hz = 3000.0f; p.bell2Db = 6.0f; p.bell2Q = 1.0f; });
        rig.load (0, impulse);
        const auto in = sine (48000, 3000.0);
        auto [l, r] = rig.run (in);
        const float db = juce::Decibels::gainToDecibels (rms (l, 24000) / rms (in, 24000));
        CHECK (std::abs (db - 6.0f) < 0.2f, "gain was %.2f dB", db);
    });

    test ("IR recorded at 96 kHz is resampled to the session", [&] {
        // A short decaying 1 kHz burst at 96 kHz; at 48 kHz the engine should still pass
        // a 1 kHz tone at about the same gain as the same burst built at 48 kHz.
        auto burst = [] (double rate) {
            std::vector<float> h ((size_t) (0.02 * rate));
            for (size_t i = 0; i < h.size(); ++i)
                h[i] = (float) (std::exp (-(double) i / (0.003 * rate)) * std::cos (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / rate));
            return h;
        };
        const auto in = sine (48000, 1000.0);
        Rig native; native.load (0, burst (sr));
        Rig resampled; resampled.load (0, burst (96000.0), 96000.0, (int) (0.02 * sr));
        const float a = rms (native.run (in).first, 24000), b = rms (resampled.run (in).first, 24000);
        const float diff = juce::Decibels::gainToDecibels (b / a);
        CHECK (std::isfinite (diff) && std::abs (diff) < 3.5f, "difference %.2f dB", diff);
    });

    test ("reads a stereo WAV as mono at its own rate", [&] {
        auto file = juce::File::createTempFile (".wav");
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
            auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (44100.0)
                                                                                     .withNumChannels (2)
                                                                                     .withBitsPerSample (24));
            juce::AudioBuffer<float> b (2, 100);
            b.clear(); b.setSample (0, 0, 0.5f); b.setSample (1, 0, 0.25f);
            CHECK (writer != nullptr, "could not create writer");
            if (writer) writer->writeFromAudioSampleBuffer (b, 0, 100);
        }
        const auto ir = readIRFile (file);
        CHECK (ir.ok(), "error: %s", ir.error.toRawUTF8());
        CHECK (ir.buffer.getNumChannels() == 1 && ir.buffer.getNumSamples() == 100, "shape %dx%d", ir.buffer.getNumChannels(), ir.buffer.getNumSamples());
        CHECK (std::abs (ir.buffer.getSample (0, 0) - 0.375f) < 1e-3f, "first sample %g", ir.buffer.getSample (0, 0));
        CHECK (std::abs (ir.sampleRate - 44100.0) < 1e-6, "rate %g", ir.sampleRate);
        CHECK (! readIRFile (juce::File::getCurrentWorkingDirectory().getChildFile ("missing.wav")).ok(), "missing file loaded");
        file.deleteFile();
    });


    test ("analyses an IR's start, tail and length", [&] {
        std::vector<float> h ((size_t) (0.5 * sr), 0.0f);
        const int onset = 144;                                   // 3 ms of silence
        for (size_t i = (size_t) onset; i < h.size(); ++i)
            h[i] = (float) std::exp (-(double) (i - onset) / (0.01 * sr));   // 10 ms decay
        const auto info = analyseIR (toBuffer (h), sr);
        CHECK (std::abs (info.lengthMs - 500.0) < 0.1, "length %g", info.lengthMs);
        CHECK (std::abs (info.onsetMs - 3.0) < 0.05, "onset %g", info.onsetMs);
        // -60 dB on a 10 ms exponential arrives 69 ms after the onset.
        CHECK (std::abs (info.tailMs - (3.0 + 69.08)) < 0.5, "tail %g", info.tailMs);
    });

    test ("align start trims leading silence but keeps a little pre-roll", [&] {
        std::vector<float> h (1000, 0.0f);
        h[200] = 1.0f; h[201] = 0.5f;
        const auto out = shapeIR (toBuffer (h), sr, true, fullLengthMs);
        const int pre = (int) std::round (alignPreRollMs * sr / 1000.0);
        CHECK (out.getNumSamples() == 1000 - 200 + pre, "length %d", out.getNumSamples());
        CHECK (std::abs (out.getSample (0, pre) - 1.0f) < 1e-6f, "peak moved");
        const auto untouched = shapeIR (toBuffer (h), sr, false, fullLengthMs);
        CHECK (untouched.getNumSamples() == 1000 && std::abs (untouched.getSample (0, 200) - 1.0f) < 1e-6f, "align off changed the IR");
    });

    test ("length cuts the tail with a fade and removes a late reflection", [&] {
        std::vector<float> h ((size_t) (0.4 * sr), 0.0f);
        for (size_t i = 0; i < 2400; ++i) h[i] = (float) std::exp (-(double) i / 300.0);
        h[(size_t) (0.25 * sr)] = 0.2f;                          // a reflection 250 ms in
        const auto out = shapeIR (toBuffer (h), sr, false, 100.0);
        CHECK (out.getNumSamples() == (int) (0.1 * sr), "length %d", out.getNumSamples());
        CHECK (std::abs (out.getSample (0, out.getNumSamples() - 1)) < 1e-6f, "no fade at the end");
        CHECK (std::abs (out.getSample (0, 0) - 1.0f) < 1e-6f, "start changed");
    });

    // Magnitude in dB of a signal at one frequency, by a direct DFT.
    auto dftDb = [] (const std::vector<float>& y, double hz) {
        double re = 0.0, im = 0.0;
        for (size_t n = 0; n < y.size(); ++n)
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * hz * (double) n / sr;
            re += y[n] * std::cos (w);
            im -= y[n] * std::sin (w);
        }
        return 20.0 * std::log10 (std::hypot (re, im) + 1e-30);
    };

    test ("response screen curve matches what the engine plays", [&] {
        // Two different IRs, B starting 20 samples late, blended 70/30 with B's polarity flipped
        // and all four filters switched in. The screen's curve (IR blend plus EQ) must match the
        // engine's actual output at every frequency.
        const auto na = noise (200, 11), nb = noise (200, 12);
        std::vector<float> irA (200), irB (220, 0.0f);
        for (size_t i = 0; i < 200; ++i)
        {
            irA[i] = na[i] * (float) std::exp (-(double) i / 40.0);
            irB[i + 20] = nb[i] * (float) std::exp (-(double) i / 60.0);
        }

        Rig rig;
        rig.set ([] (auto& p) {
            p.blend = 0.3f; p.phaseB = true;
            p.lowCutHz = 120.0f; p.highCutHz = 7000.0f;
            p.bell1Hz = 250.0f; p.bell1Db = 5.0f; p.bell1Q = 1.2f;
            p.bell2Hz = 3000.0f; p.bell2Db = -4.0f; p.bell2Q = 1.5f;
        });
        rig.load (0, irA);
        rig.load (1, irB);
        std::vector<float> click ((size_t) sr, 0.0f);
        click[0] = 1.0f;
        const auto out = rig.run (click).first;

        const auto hz = logFrequencies (48, 40.0, 18000.0);
        const auto ir = blendedIRDb (irSpectrum (toBuffer (irA), sr, hz, energyGain (toBuffer (irA))), irSpectrum (toBuffer (irB), sr, hz, energyGain (toBuffer (irB))), rig.params, hz, 0.0);
        const auto eq = eqResponseDb (rig.params, sr, hz);

        double peak = -1e9, worst = 0.0, worstHz = 0.0;
        for (size_t i = 0; i < hz.size(); ++i) peak = std::max (peak, (double) (ir[i] + eq[i]));
        for (size_t i = 0; i < hz.size(); ++i)
        {
            const double predicted = ir[i] + eq[i];
            if (predicted < peak - 40.0) continue;        // skip deep notches, where tiny errors look huge in dB
            const double err = std::abs (dftDb (out, hz[i]) - predicted);
            if (err > worst) { worst = err; worstHz = hz[i]; }
        }
        CHECK (worst < 0.1, "off by %.3f dB at %.0f Hz", worst, worstHz);
    });

    test ("response curve of an IR at 44.1 kHz matches a direct DFT", [&] {
        const double rate = 44100.0;
        const auto nz = noise (300, 5);
        std::vector<float> h (300);
        for (size_t i = 0; i < h.size(); ++i) h[i] = nz[i] * (float) std::exp (-(double) i / 50.0);
        const auto u = unitEnergy (h);

        const auto hz = logFrequencies (30, 30.0, 20000.0);
        const auto got = blendedIRDb (irSpectrum (toBuffer (h), rate, hz, energyGain (toBuffer (h))), {}, EngineParams {}, hz, 0.0);
        double worst = 0.0;
        for (size_t i = 0; i < hz.size(); ++i)
        {
            double re = 0.0, im = 0.0;
            for (size_t n = 0; n < u.size(); ++n)
            {
                const double w = 2.0 * juce::MathConstants<double>::pi * hz[i] * (double) n / rate;
                re += u[n] * std::cos (w);
                im -= u[n] * std::sin (w);
            }
            worst = std::max (worst, std::abs (20.0 * std::log10 (std::hypot (re, im)) - got[i]));
        }
        CHECK (worst < 0.1, "off by %.3f dB", worst);
    });

    test ("smoothing keeps a flat response flat and an empty slot silent", [&] {
        std::vector<float> impulse (64, 0.0f); impulse[5] = 0.3f;
        const auto& hz = responseFrequencies();
        const auto flat = blendedIRDb (irSpectrum (toBuffer (impulse), sr, hz, energyGain (toBuffer (impulse))), {}, EngineParams {}, hz, 1.0 / 6.0);
        float worst = 0.0f;
        for (size_t i = 0; i < hz.size() && hz[i] < sr * 0.5; ++i) worst = std::max (worst, std::abs (flat[i]));
        CHECK (worst < 0.01f, "flat response wanders by %.3f dB", worst);

        EngineParams allB; allB.blend = 1.0f;                // slot A loaded, blend all the way to empty B
        const auto silent = blendedIRDb (irSpectrum (toBuffer (impulse), sr, hz, energyGain (toBuffer (impulse))), {}, allB, hz, 1.0 / 6.0);
        CHECK (silent[100] < -150.0f, "expected silence, got %.1f dB", silent[100]);
        CHECK (irSpectrum (toBuffer (std::vector<float> (32, 0.0f)), sr, hz, 1.0).empty(), "silent IR gave a spectrum");
    });

    // ---- Capture ----
    // A stand-in cab: 15 ms of decaying noise through a 70 Hz high pass and a 6 kHz low pass, as a
    // real cab rolls off, at half level so level errors would show.
    const auto capNoise = noise (720, 21);
    std::vector<float> capCab (720);
    {
        juce::dsp::IIR::Filter<float> hp, lp;
        hp.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, 70.0f);
        lp.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, 6000.0f);
        for (size_t i = 0; i < capCab.size(); ++i)
            capCab[i] = 0.5f * lp.processSample (hp.processSample (capNoise[i] * (float) std::exp (-(double) i / 50.0)));
    }
    size_t capCabPeak = 0;
    for (size_t i = 0; i < capCab.size(); ++i) if (std::abs (capCab[i]) > std::abs (capCab[capCabPeak])) capCabPeak = i;

    // What an interface would record: the played take through `shaper` and the cab, `latency` samples
    // late, cut to the take's length, with white noise at noiseDb dBFS.
    auto record = [&] (const SweepSpec& spec, int latency, double noiseDb, std::function<float (float)> shaper) {
        auto played = makeSweepTake (spec);
        for (auto& v : played) v = shaper (v);
        const auto y = convolveDirect (played, capCab);
        std::vector<float> take ((size_t) spec.takeSamples(), 0.0f);
        const auto hiss = noise ((int) take.size(), 99);
        const float hissGain = juce::Decibels::decibelsToGain ((float) noiseDb);
        for (size_t i = 0; i < take.size(); ++i)
            take[i] = (i >= (size_t) latency ? y[i - (size_t) latency] : 0.0f) + hiss[i] * hissGain;
        return take;
    };

    // Worst difference in dB between two IRs' spectra from 100 Hz to 15 kHz, after removing
    // `offsetDb` from the first. Frequencies in deep notches of the reference are skipped.
    auto spectrumError = [&] (const std::vector<float>& got, const std::vector<float>& want, double offsetDb) {
        const auto hz = logFrequencies (40, 100.0, 15000.0);
        double ref = -1e9, worst = 0.0;
        for (double f : hz) ref = std::max (ref, dftDb (want, f));
        for (double f : hz)
        {
            const double w = dftDb (want, f);
            if (w < ref - 30.0) continue;
            worst = std::max (worst, std::abs (dftDb (got, f) - offsetDb - w));
        }
        return worst;
    };

    test ("sweep rises from 20 Hz to 20 kHz at the set level, and its inverse is flat", [&] {
        SweepSpec spec; spec.seconds = 3.0; spec.levelDb = -12.0;
        const auto sweep = makeSweep (spec);
        CHECK ((int) sweep.size() == 144000, "length %d", (int) sweep.size());
        float peak = 0.0f;
        for (auto v : sweep) peak = std::max (peak, std::abs (v));
        CHECK (std::abs (juce::Decibels::gainToDecibels (peak) + 12.0f) < 0.05f, "peak %.2f dBFS", juce::Decibels::gainToDecibels (peak));
        CHECK (std::abs (sweep.front()) < 1e-6f, "doesn't start from silence");

        // Halfway through, an exponential sweep from 20 Hz to 20 kHz is at sqrt (20 * 20000) = 632 Hz.
        int first = -1, last = -1, crossings = 0;
        for (int i = 72000 - 2400; i < 72000 + 2400; ++i)
            if (sweep[(size_t) i] <= 0.0f && sweep[(size_t) i + 1] > 0.0f) { if (first < 0) first = i; last = i; ++crossings; }
        const double hz = (crossings - 1) * sr / (last - first);
        CHECK (std::abs (hz - 632.5) < 10.0, "mid frequency %.1f Hz", hz);

        // Sweep then inverse: the product of their spectra must be 0 dB across the band.
        const auto inv = makeInverseSweep (spec);
        double worst = 0.0;
        for (double f : { 50.0, 100.0, 1000.0, 5000.0, 15000.0 })
            worst = std::max (worst, std::abs (dftDb (sweep, f) + dftDb (inv, f)));
        CHECK (worst < 0.3, "sweep then inverse is %.2f dB off flat", worst);
    });

    test ("capture recovers a cab IR's level and tone through latency and noise", [&] {
        SweepSpec spec; spec.seconds = 3.0;
        const int latency = 317;
        const auto take = record (spec, latency, -90.0, [] (float v) { return v; });
        const auto d = deconvolve (take, spec);

        const int expectedPeak = d.zeroDelayIndex + latency + (int) capCabPeak;
        CHECK (d.peakIndex == expectedPeak, "peak at %d, expected %d", d.peakIndex, expectedPeak);
        CHECK (std::abs (d.latencyMs (sr) - 1000.0 * (latency + (int) capCabPeak) / sr) < 1e-6, "latency %.3f ms", d.latencyMs (sr));
        CHECK (d.noiseFloorDb < -70.0, "noise floor %.1f dB", d.noiseFloorDb);

        // Trimmed at a fixed start (as a set would be), without normalising, the IR keeps the cab's true level.
        TrimSpec t; t.normalise = false; t.startIndex = d.zeroDelayIndex + latency; t.lengthMs = 100.0; t.fadeMs = 5.0;
        const auto ir = extractIR (d, sr, t);
        const double err = spectrumError (ir, capCab, 0.0);
        CHECK (err < 0.2, "spectrum off by %.3f dB", err);

        // Trimmed at its own peak with the default pre-roll, as a single capture would be.
        TrimSpec own; own.normalise = false; own.lengthMs = 100.0; own.fadeMs = 5.0;
        const auto ownIR = extractIR (d, sr, own);
        CHECK (ownStartIndex (d, sr, own.preRollMs) == d.peakIndex - 24, "own start");
        std::vector<float> ownWant;                                // the cab from 24 samples before its peak
        for (int i = (int) capCabPeak - 24; i < (int) capCab.size(); ++i) ownWant.push_back (i < 0 ? 0.0f : capCab[(size_t) i]);
        const double ownErr = spectrumError (ownIR, ownWant, 0.0);
        CHECK (ownErr < 0.3, "own-peak trim off by %.3f dB", ownErr);
    });

    test ("capture rejects speaker distortion and reports a noisy room", [&] {
        SweepSpec spec; spec.seconds = 3.0;
        // Soft clipping before the cab: its harmonics land before the direct sound and get trimmed off.
        const auto take = record (spec, 200, -90.0, [] (float v) { return std::tanh (3.0f * v) / 3.0f; });
        const auto d = deconvolve (take, spec);
        CHECK (d.peakIndex == d.zeroDelayIndex + 200 + (int) capCabPeak, "peak at %d", d.peakIndex - d.zeroDelayIndex);

        TrimSpec t; t.normalise = false; t.lengthMs = 100.0; t.fadeMs = 5.0; t.preRollMs = 0.0;
        t.startIndex = d.zeroDelayIndex + 200;
        const auto ir = extractIR (d, sr, t);
        // Clipping lowers the level a little, evenly across the band; the tone must be unchanged.
        const double offset = dftDb (ir, 1000.0) - dftDb (capCab, 1000.0);
        const double err = spectrumError (ir, capCab, offset);
        CHECK (err < 0.5, "tone off by %.3f dB after distortion", err);

        // The noise floor reading must match the room noise alone run through the inverse sweep,
        // measured in the same window, relative to the clean capture's peak.
        const auto linear = [] (float v) { return v; };
        const auto clean = deconvolve (record (spec, 200, -400.0, linear), spec);
        for (double roomDb : { -90.0, -50.0 })
        {
            const auto hissOnly = noise (spec.takeSamples(), 99);
            std::vector<float> hiss (hissOnly.size());
            for (size_t i = 0; i < hiss.size(); ++i) hiss[i] = hissOnly[i] * juce::Decibels::decibelsToGain ((float) roomDb);
            const auto n = fftConvolve (hiss, makeInverseSweep (spec));
            const int from = clean.peakIndex + (int) (0.6 * sr), to = clean.peakIndex + (int) (1.0 * sr);
            double sum = 0.0;
            for (int i = from; i < to; ++i) sum += (double) n[(size_t) i] * n[(size_t) i];
            const double want = 20.0 * std::log10 (std::sqrt (sum / (to - from)) / clean.peak);
            const double got = deconvolve (record (spec, 200, roomDb, linear), spec).noiseFloorDb;
            CHECK (std::abs (got - want) < 1.0, "room at %.0f dBFS: noise floor %.1f dB, expected %.1f dB", roomDb, got, want);
        }

        SweepSpec shortTail = spec; shortTail.postSilenceSeconds = 0.3;
        CHECK (std::isnan (deconvolve (record (shortTail, 200, -90.0, [] (float v) { return v; }), shortTail).noiseFloorDb),
               "noise floor reported without enough tail");
    });

    test ("trimmed IR fades out, normalises to -1 dBFS and survives a WAV round trip", [&] {
        SweepSpec spec; spec.seconds = 3.0;
        const auto d = deconvolve (record (spec, 50, -90.0, [] (float v) { return v; }), spec);
        TrimSpec t; t.lengthMs = 50.0; t.fadeMs = 10.0; t.preRollMs = 0.5;
        const auto ir = extractIR (d, sr, t);
        CHECK ((int) ir.size() == 2400, "length %d", (int) ir.size());
        CHECK (ir.back() == 0.0f, "no fade at the end");
        float peak = 0.0f; size_t at = 0;
        for (size_t i = 0; i < ir.size(); ++i) if (std::abs (ir[i]) > peak) { peak = std::abs (ir[i]); at = i; }
        CHECK (std::abs (juce::Decibels::gainToDecibels (peak) + 1.0f) < 0.01f, "peak %.3f dBFS", juce::Decibels::gainToDecibels (peak));
        CHECK (at == 24, "peak at sample %d, expected 24 (0.5 ms pre-roll)", (int) at);

        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("irpaul-capture-test/take.wav");
        CHECK (writeMonoWav (file, ir, 44100.0).isEmpty(), "write failed");
        const auto back = readIRFile (file);
        CHECK (back.ok() && back.buffer.getNumSamples() == (int) ir.size() && std::abs (back.sampleRate - 44100.0) < 1e-6, "read back failed");
        float err = 0.0f;
        for (int i = 0; back.ok() && i < back.buffer.getNumSamples(); ++i) err = std::max (err, std::abs (back.buffer.getSample (0, i) - ir[(size_t) i]));
        CHECK (err < 2e-7f, "24-bit round trip error %g", err);
        file.getParentDirectory().deleteRecursively();
    });

    test ("library scan finds IRs in packs and subfolders", [&] {
        auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("irpaul-lib-test-" + juce::String (juce::Random::getSystemRandom().nextInt()));
        auto touch = [&] (const juce::String& rel) { auto f = root.getChildFile (rel); f.getParentDirectory().createDirectory(); f.replaceWithText ("x"); };
        touch ("Greenback 4x12/SM57 cap edge.wav");
        touch ("Greenback 4x12/close/R121 cone.WAV");
        touch ("Alnico 2x12/57 edge.aiff");
        touch ("Alnico 2x12/readme.txt");
        touch ("Alnico 2x12/._57 edge.aiff");                     // macOS metadata file, skipped

        const auto all = scanLibraryFolders ({ root.getFullPathName(), root.getFullPathName() + "/missing" });
        CHECK (all.size() == 3, "found %d", (int) all.size());
        const auto packs = libraryPacks (all);
        CHECK (packs.size() == 2 && packs.contains ("Greenback 4x12") && packs.contains ("Alnico 2x12"),
               "packs: %s", packs.joinIntoString (", ").toRawUTF8());

        const auto hits = filterLibrary (all, "r121 CONE", {});
        CHECK (hits.size() == 1 && all[(size_t) hits[0]].name == "R121 cone", "search found %d", (int) hits.size());
        CHECK (filterLibrary (all, "", "Greenback 4x12").size() == 2, "pack filter");
        CHECK (filterLibrary (all, "edge", "Alnico 2x12").size() == 1, "search within pack");
        CHECK (filterLibrary (all, "nothing like this", {}).empty(), "false match");

        // Adding a single pack folder names the pack after the folder.
        const auto single = scanLibraryFolders ({ root.getChildFile ("Greenback 4x12").getFullPathName() });
        CHECK (single.size() == 2 && single[0].pack == "Greenback 4x12" && single[1].pack == "Greenback 4x12", "single pack");

        // Once the root has IR files of its own, it is one pack and its subfolders don't split it.
        touch ("loose.flac");
        const auto mixed = scanLibraryFolders ({ root.getFullPathName() });
        CHECK (mixed.size() == 4 && libraryPacks (mixed).size() == 1 && mixed[0].pack == root.getFileName(), "root as pack");
        root.deleteRecursively();
    });

    test ("previous and next step through the filtered list and wrap around", [&] {
        std::vector<LibraryEntry> all;
        for (auto name : { "a", "b", "c", "d", "e" })
            all.push_back ({ juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (name) + ".wav"), "pack", name });
        const std::vector<int> shown { 1, 3, 4 };               // b, d, e after a search
        auto name = [&] (int i) { return i < 0 ? juce::String ("none") : all[(size_t) i].name; };

        CHECK (name (stepThrough (all, shown, all[1].file, 1)) == "d", "b next %s", name (stepThrough (all, shown, all[1].file, 1)).toRawUTF8());
        CHECK (name (stepThrough (all, shown, all[4].file, 1)) == "b", "e next wraps to %s", name (stepThrough (all, shown, all[4].file, 1)).toRawUTF8());
        CHECK (name (stepThrough (all, shown, all[1].file, -1)) == "e", "b previous wraps to %s", name (stepThrough (all, shown, all[1].file, -1)).toRawUTF8());
        CHECK (name (stepThrough (all, shown, all[0].file, 1)) == "b", "not in list: next is the first");
        CHECK (name (stepThrough (all, shown, juce::File(), -1)) == "e", "empty slot: previous is the last");
        CHECK (stepThrough (all, {}, all[0].file, 1) == -1, "empty list");

        const auto favs = filterFavourites (all, shown, { all[3].file.getFullPathName(), all[0].file.getFullPathName() });
        CHECK (favs.size() == 1 && favs[0] == 3, "favourites within the search: %d", (int) favs.size());
    });

    std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
