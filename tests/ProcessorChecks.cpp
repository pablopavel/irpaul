// Drives IRPaulProcessor directly, as a host would: level matching between IRs, keeping a mic
// set's balance, and songs that reopen with their IRs even when the IR files have gone.
// Each check compares against a direct measurement of the processor's own output.

#include "PluginProcessor.h"
#include "IRCapture.h"
#include <cstdio>

namespace
{
int failures = 0;

#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("    FAIL line %d: ", __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

constexpr double sr = 48000.0;
constexpr int block = 512;

void test (const char* name, std::function<void()> body)
{
    const int before = failures;
    body();
    std::printf ("%s %s\n", failures == before ? "ok  " : "FAIL", name);
}

juce::File tempDir()
{
    static const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("irpaul-processor-checks");
    return dir;
}

// A cab-like IR: decaying noise, then a low pass (dark) or a high pass (bright), scaled by `level`.
juce::File writeIR (const juce::String& name, bool bright, float level)
{
    juce::Random r (bright ? 5 : 9);
    juce::dsp::IIR::Filter<float> f1, f2;
    using C = juce::dsp::IIR::Coefficients<float>;
    f1.coefficients = bright ? C::makeHighPass (sr, 900.0f) : C::makeLowPass (sr, 2500.0f);
    f2.coefficients = bright ? C::makeHighShelf (sr, 3000.0f, 0.7f, 2.0f) : C::makeLowPass (sr, 3500.0f);
    std::vector<float> h (4800);
    for (size_t i = 0; i < h.size(); ++i)
        h[i] = level * f2.processSample (f1.processSample ((r.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-(double) i / 300.0)));
    const auto file = tempDir().getChildFile (name);
    irpaul::writeMonoWav (file, h, sr);
    return file;
}

void set (IRPaulProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

// Pink noise (Paul Kellet's filter on white noise): equal power per octave, like music.
std::vector<float> pinkNoise (int n)
{
    juce::Random r (17);
    std::vector<float> out ((size_t) n);
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    for (auto& v : out)
    {
        const double w = r.nextFloat() * 2.0 - 1.0;
        b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
        b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
        v = (float) ((b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362) * 0.05);
        b6 = w * 0.115926;
    }
    return out;
}

// Runs a signal through the processor (mono in, stereo out) and returns the left channel.
std::vector<float> run (IRPaulProcessor& p, const std::vector<float>& in)
{
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    std::vector<float> out (in.size());
    for (size_t s = 0; s < in.size(); s += block)
    {
        const int n = (int) std::min ((size_t) block, in.size() - s);
        buffer.setSize (2, n, false, false, true);
        buffer.clear();
        buffer.copyFrom (0, 0, in.data() + s, n);
        p.processBlock (buffer, midi);
        std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + n, out.begin() + (long) s);
    }
    return out;
}

// Lets the convolution's background thread swap the new IRs in.
void settle (IRPaulProcessor& p)
{
    const std::vector<float> silence (block, 0.0f);
    for (int i = 0; i < 150; ++i)
    {
        run (p, silence);
        juce::Thread::sleep (2);
    }
}

// Loudness as a BS.1770 meter hears it: K-weighting, then RMS, ignoring the first half second.
double loudnessDb (const std::vector<float>& y)
{
    juce::dsp::IIR::Filter<double> shelf, highPass;
    using C = juce::dsp::IIR::Coefficients<double>;
    shelf.coefficients = C::makeHighShelf (sr, 1681.974450955533, 0.7071752369554196, juce::Decibels::decibelsToGain (3.999843853973347));
    highPass.coefficients = C::makeHighPass (sr, 38.13547087602444, 0.5003270373238773);
    double sum = 0.0;
    const size_t from = (size_t) (0.5 * sr);
    for (size_t i = 0; i < y.size(); ++i)
    {
        const double k = highPass.processSample (shelf.processSample (y[i]));
        if (i >= from) sum += k * k;
    }
    return 10.0 * std::log10 (sum / (double) (y.size() - from) + 1e-30);
}

std::unique_ptr<IRPaulProcessor> makeProcessor()
{
    auto p = std::make_unique<IRPaulProcessor>();
    p->setPlayConfigDetails (1, 2, sr, block);
    p->prepareToPlay (sr, block);
    set (*p, "lowCut", 20.0f);       // tone filters off, so only the IRs shape the sound
    set (*p, "highCut", 20000.0f);
    return p;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    tempDir().deleteRecursively();
    const auto noise = pinkNoise ((int) (3.0 * sr));
    const double dry = loudnessDb (noise);

    test ("level match makes a dark and a bright cab equally loud, and as loud as the DI", [&] {
        auto p = makeProcessor();
        p->loadSlot (0, writeIR ("dark.wav", false, 1.0f));
        p->loadSlot (1, writeIR ("bright.wav", true, 1.0f));
        settle (*p);
        set (*p, "blend", 0.0f);
        const double a = loudnessDb (run (*p, noise));
        set (*p, "blend", 100.0f);
        const double b = loudnessDb (run (*p, noise));
        CHECK (std::abs (a - b) < 0.5, "dark %.2f dB, bright %.2f dB", a, b);
        CHECK (std::abs (a - dry) < 0.5, "cab %.2f dB vs DI %.2f dB", a, dry);
    });

    test ("keep set balance holds the recorded level difference between A and B", [&] {
        for (int mode : { 0, 1 })
        {
            auto p = makeProcessor();
            set (*p, "levelMatch", (float) mode);
            p->loadSlot (0, writeIR ("set-a.wav", false, 1.0f));
            p->loadSlot (1, writeIR ("set-b.wav", false, 0.5f));    // the same mic, 6 dB quieter
            settle (*p);
            set (*p, "blend", 0.0f);
            const double a = loudnessDb (run (*p, noise));
            set (*p, "blend", 100.0f);
            const double b = loudnessDb (run (*p, noise));
            const double want = mode == 1 ? -6.0206 : 0.0;
            CHECK (std::abs ((b - a) - want) < 0.1, "%s: B is %.2f dB from A, expected %.2f dB",
                   mode == 1 ? "keep set balance" : "each IR", b - a, want);
        }
    });

    test ("a song reopens with its IRs after the files are deleted", [&] {
        const auto file = writeIR ("song-a.wav", false, 1.0f);
        auto original = makeProcessor();
        original->loadSlot (0, file);
        set (*original, "bell2Gain", 3.0f);
        settle (*original);
        const auto want = run (*original, noise);

        juce::MemoryBlock song;
        original->getStateInformation (song);
        std::printf ("     song state is %d KB with a 100 ms IR saved in it\n", (int) song.getSize() / 1024);
        file.deleteFile();

        auto reopened = makeProcessor();
        reopened->setStateInformation (song.getData(), (int) song.getSize());
        settle (*reopened);
        const auto info = reopened->getSlotInfo (0);
        CHECK (info.loaded && info.fromSong, "slot A loaded %d, from song %d", (int) info.loaded, (int) info.fromSong);
        CHECK (reopened->getSlotFile (0) == file, "file path not kept");
        const auto got = run (*reopened, noise);
        float err = 0.0f;
        for (size_t i = 0; i < got.size(); ++i) err = std::max (err, std::abs (got[i] - want[i]));
        CHECK (err < 1e-5f, "reopened song differs by %g", err);
    });

    test ("an older song with a missing file says which file is missing", [&] {
        auto p = makeProcessor();
        p->loadSlot (0, writeIR ("old.wav", false, 1.0f));
        juce::MemoryBlock song;
        p->getStateInformation (song);
        auto xml = juce::AudioProcessor::getXmlFromBinary (song.getData(), (int) song.getSize());
        xml->removeAttribute ("slotAAudio");                       // songs saved before IR audio was kept
        xml->setAttribute ("slotA", tempDir().getChildFile ("gone.wav").getFullPathName());
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary (*xml, old);

        auto reopened = makeProcessor();
        reopened->setStateInformation (old.getData(), (int) old.getSize());
        const auto info = reopened->getSlotInfo (0);
        CHECK (! info.loaded && info.missingName == "gone.wav", "loaded %d, missing '%s'", (int) info.loaded, info.missingName.toRawUTF8());
    });

    // Hosts differ in how they call a plugin. The output must not depend on any of it.
    test ("odd hosts: block sizes, re-prepares and stereo input give the same sound", [&] {
        const auto irFile = writeIR ("host.wav", false, 1.0f);
        auto reference = makeProcessor();
        reference->loadSlot (0, irFile);
        set (*reference, "bell2Gain", 3.0f);
        settle (*reference);
        const auto want = run (*reference, noise);

        auto compare = [&want, &noise] (const std::vector<float>& got, const char* what, double seconds) {
            float err = 0.0f;
            for (size_t i = 0; i < got.size(); ++i) err = std::max (err, std::abs (got[i] - want[i]));
            CHECK (err < 1e-4f, "%s: differs from the normal run by %g", what, err);
            std::printf ("     %-52s %5.1f%% of real time\n", what, 100.0 * seconds / (noise.size() / sr));
        };

        // Feeds the noise in blocks of the given sizes, through a buffer with the given channels.
        auto feed = [&] (IRPaulProcessor& p, std::function<int (int)> nextSize, int inChannels, double& seconds) {
            juce::MidiBuffer midi;
            juce::AudioBuffer<float> buffer (2, 8192);
            std::vector<float> out (noise.size());
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (size_t s = 0, k = 0; s < noise.size(); ++k)
            {
                const int n = (int) std::min ((size_t) nextSize ((int) k), noise.size() - s);
                buffer.setSize (2, n, false, false, true);
                buffer.clear();
                for (int ch = 0; ch < inChannels; ++ch)
                    buffer.copyFrom (ch, 0, noise.data() + s, n);
                p.processBlock (buffer, midi);
                std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + n, out.begin() + (long) s);
                s += (size_t) n;
            }
            seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            return out;
        };

        auto prepared = [&] (int promisedBlock, int inChannels) {
            auto p = std::make_unique<IRPaulProcessor>();
            p->setPlayConfigDetails (inChannels, 2, sr, promisedBlock);
            p->prepareToPlay (sr, promisedBlock);
            set (*p, "lowCut", 20.0f);
            set (*p, "highCut", 20000.0f);
            set (*p, "bell2Gain", 3.0f);
            p->loadSlot (0, irFile);
            settle (*p);
            return p;
        };

        double t = 0.0;
        juce::Random r (3);
        { auto p = prepared (4096, 1); const auto got = feed (*p, [&r] (int) { return 1 + r.nextInt (4096); }, 1, t); compare (got, "random block sizes 1 to 4096", t); }
        { auto p = prepared (1, 1);    const auto got = feed (*p, [] (int) { return 1024; }, 1, t); compare (got, "host promised 1-sample blocks, sends 1024", t); }
        { auto p = prepared (128, 1);  const auto got = feed (*p, [] (int) { return 441; }, 1, t); compare (got, "host promised 128, sends 441", t); }
        { auto p = prepared (512, 2);  const auto got = feed (*p, [] (int) { return 512; }, 2, t); compare (got, "stereo input carrying the same DI", t); }
        {
            // Some hosts prepare again while the song plays (when routing or the buffer changes).
            auto p = prepared (512, 1);
            int calls = 0;
            const auto got = feed (*p, [&] (int k) {
                if (k > 0 && k % 40 == 0) { p->prepareToPlay (sr, 512); ++calls; }
                return 512; }, 1, t);
            float err = 0.0f;
            for (size_t i = 0; i < got.size(); ++i) err = std::max (err, std::abs (got[i] - want[i]));
            CHECK (err < 1e-4f, "re-prepared %d times while playing: differs by %g (a click each time)", calls, err);
        }
    });

    test ("a host that sends audio before preparing still gets the DI through", [&] {
        IRPaulProcessor p;
        p.setPlayConfigDetails (1, 2, sr, block);   // no prepareToPlay, as some hosts do
        const std::vector<float> in (noise.begin(), noise.begin() + 4 * block);
        const auto out = run (p, in);
        float err = 0.0f;
        for (size_t i = 0; i < in.size(); ++i) err = std::max (err, std::abs (out[i] - in[i]));
        CHECK (err < 1e-6f, "the DI changed by %g", err);
    });

    // AirDAW prepares every plugin for 8192-sample blocks, then sends 64 at a time at 96 kHz. The
    // convolution must not size its work by the promise, or each small block costs a huge FFT.
    test ("a host promising 8192-sample blocks but sending 64 at 96 kHz keeps up", [&] {
        for (bool withIR : { false, true })
        {
            constexpr double rate = 96000.0;
            constexpr int size = 64;
            IRPaulProcessor p;
            p.setPlayConfigDetails (2, 2, rate, 8192);
            p.prepareToPlay (rate, 8192);
            if (withIR) { p.loadSlot (0, writeIR ("airdaw.wav", false, 1.0f)); settle (p); }

            juce::AudioBuffer<float> buffer (2, size);
            juce::MidiBuffer midi;
            const double budgetMs = 1000.0 * size / rate;
            double worst = 0.0, total = 0.0;
            const int blocks = (int) (2.0 * rate) / size;
            for (int b = 0; b < blocks; ++b)
            {
                buffer.clear();
                for (int ch = 0; ch < 2; ++ch)
                    buffer.copyFrom (ch, 0, noise.data() + (size_t) (b * size) % (noise.size() - size), size);
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                p.processBlock (buffer, midi);
                const double took = juce::Time::getMillisecondCounterHiRes() - t0;
                worst = std::max (worst, took);
                total += took;
            }
            const double average = total / (blocks * budgetMs);
            std::printf ("     %s: %4.1f%% of real time on average, slowest block %3.0f%% of its time\n",
                         withIR ? "with an IR" : "no IR     ", 100.0 * average, 100.0 * worst / budgetMs);
            CHECK (average < 0.1, "%s uses %.0f%% of real time", withIR ? "with an IR it" : "with no IR it", 100.0 * average);
        }
    });

    // Small host buffers make zero-latency convolution work harder. Two 2-second room IRs is the worst case.
    test ("two IRs keep up at small buffer sizes", [&] {
      for (double seconds : { 0.2, 2.0 })
      {
        juce::Random r (11);
        std::vector<float> room ((size_t) (seconds * sr));
        for (size_t i = 0; i < room.size(); ++i)
            room[i] = (r.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-(double) i / (0.2 * seconds * sr));
        const auto roomFile = tempDir().getChildFile ("room.wav");
        irpaul::writeMonoWav (roomFile, room, sr);
        std::printf ("     two %.1f s IRs:\n", seconds);

        for (int size : { 16, 32, 64, 128 })
        {
            auto p = std::make_unique<IRPaulProcessor>();
            p->setPlayConfigDetails (1, 2, sr, size);
            p->prepareToPlay (sr, size);
            p->loadSlot (0, roomFile);
            p->loadSlot (1, roomFile);
            set (*p, "blend", 50.0f);
            settle (*p);

            juce::AudioBuffer<float> buffer (2, size);
            juce::MidiBuffer midi;
            const double budgetMs = 1000.0 * size / sr;
            double worst = 0.0;
            int heavy = 0, blocks = 0;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (size_t s = 0; s + (size_t) size <= noise.size(); s += (size_t) size, ++blocks)
            {
                buffer.clear();
                buffer.copyFrom (0, 0, noise.data() + s, size);
                const auto b0 = juce::Time::getMillisecondCounterHiRes();
                p->processBlock (buffer, midi);
                const double took = juce::Time::getMillisecondCounterHiRes() - b0;
                worst = std::max (worst, took);
                heavy += took > 0.5 * budgetMs ? 1 : 0;
            }
            const double average = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 / (noise.size() / sr);
            std::printf ("     %3d-sample buffer: %4.1f%% of real time on average, slowest block %3.0f%% of its time, %d of %d blocks over half\n",
                         size, 100.0 * average, 100.0 * worst / budgetMs, heavy, blocks);
            CHECK (average < 0.5, "%d-sample buffer uses %.0f%% of real time", size, 100.0 * average);
        }
      }
    });

    tempDir().deleteRecursively();
    std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
