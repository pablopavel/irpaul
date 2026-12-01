#include "ResponseScreen.h"

namespace
{
    // Colours and scale from the mock-up.
    const juce::Colour ink { 0xffece6d8 }, red { 0xffe8492f }, green { 0xff8fd694 }, label { 0xff8f988f },
                       well { 0xff0b0c0c }, glassTop { 0xff151a17 }, glassBottom { 0xff090b0a };
    constexpr float topDb = 12.0f, bottomDb = -36.0f;
    constexpr float padLeft = 38.0f, padRight = 12.0f, padTop = 30.0f, padBottom = 24.0f;
    constexpr float handleSize = 20.0f, grabRadius = 26.0f;
    constexpr double smoothingOctaves = 1.0 / 6.0;
}

ResponseScreen::ResponseScreen (IRPaulProcessor& p)
    : processor (p), hz (irpaul::responseFrequencies())
{
    auto param = [&p] (const char* id) { return p.apvts.getParameter (id); };

    handles[lowCut].name = "Low cut";   handles[lowCut].label = "L";   handles[lowCut].freq = param ("lowCut");
    handles[highCut].name = "High cut"; handles[highCut].label = "H";  handles[highCut].freq = param ("highCut");
    handles[bell1].name = "Body";       handles[bell1].label = "1";
    handles[bell1].freq = param ("bell1Freq"); handles[bell1].gain = param ("bell1Gain"); handles[bell1].q = param ("bell1Q");
    handles[bell2].name = "Presence";   handles[bell2].label = "2";
    handles[bell2].freq = param ("bell2Freq"); handles[bell2].gain = param ("bell2Gain"); handles[bell2].q = param ("bell2Q");

    for (auto& h : handles)
    {
        attach (h.freqAtt, h.freq, false);
        if (h.gain != nullptr) attach (h.gainAtt, h.gain, false);
        if (h.q != nullptr)    attach (h.qAtt, h.q, false);
    }
    attach (irWatchers[0], param ("blend"), true);
    attach (irWatchers[1], param ("phaseA"), true);
    attach (irWatchers[2], param ("phaseB"), true);

    recomputeEQ();
    recomputeIR();

    processor.setScopeActive (true);
    startTimerHz (30);
}

ResponseScreen::~ResponseScreen()
{
    processor.setScopeActive (false);
}

void ResponseScreen::timerCallback()
{
    const int got = processor.readScope (incoming.data(), (int) incoming.size());
    if (got == 0)
    {
        // Nothing arriving: the host has stopped processing. Let the line go after half a second.
        if (liveVisible && ++quietFrames > 15)
        {
            liveVisible = false;
            repaint();
        }
        return;
    }
    quietFrames = 0;

    for (int i = 0; i < got; ++i)
    {
        ring[(size_t) ringPos] = incoming[(size_t) i];
        ringPos = (ringPos + 1) % fftSize;
    }

    // The last fftSize samples in time order, windowed, then their magnitudes.
    std::fill (fftData.begin(), fftData.end(), 0.0f);
    for (int i = 0; i < fftSize; ++i)
        fftData[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)];
    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const double rate = processor.getSessionRate();
    if (rate != binsRate)
    {
        binsRate = rate;
        bandBins.resize (hz.size());
        const double binHz = rate / fftSize;
        for (size_t i = 0; i < hz.size(); ++i)
        {
            const int lo = juce::jlimit (1, fftSize / 2, (int) std::lround (hz[i] * std::pow (2.0, -smoothingOctaves / 2.0) / binHz));
            const int hi = juce::jlimit (lo, fftSize / 2, (int) std::lround (hz[i] * std::pow (2.0, smoothingOctaves / 2.0) / binHz));
            bandBins[i] = { lo, hi };
        }
        livePower.assign (hz.size(), 0.0f);
    }

    // Power in each band, scaled so the bands add up to the signal's power (a full-scale sine reads -3 dB).
    const float scale = 2.0f / ((float) fftSize * (float) fftSize * 0.375f);
    for (size_t i = 0; i < hz.size(); ++i)
    {
        float p = 0.0f;
        for (int k = bandBins[i].first; k <= bandBins[i].second; ++k)
            p += fftData[(size_t) k] * fftData[(size_t) k];
        p *= scale;
        livePower[i] = liveVisible ? 0.75f * livePower[i] + 0.25f * p : p;
    }
    liveVisible = true;
    repaint();
}

void ResponseScreen::attach (std::unique_ptr<juce::ParameterAttachment>& att, juce::RangedAudioParameter* p, bool reshapesIR)
{
    jassert (p != nullptr);
    // Called on the message thread whenever the host, a knob or automation changes the parameter.
    att = std::make_unique<juce::ParameterAttachment> (*p, [this, reshapesIR] (float) {
        if (reshapesIR) recomputeIR();
        else            recomputeEQ();
    });
}

void ResponseScreen::refreshIR() { recomputeIR(); }

void ResponseScreen::recomputeEQ()
{
    eqDb = irpaul::eqResponseDb (processor.getEngineParams(), processor.getSessionRate(), hz);
    repaint();
}

void ResponseScreen::recomputeIR()
{
    const auto a = processor.getSlotSpectrum (0), b = processor.getSlotSpectrum (1);
    anyIR = ! a.empty() || ! b.empty();
    silent = false;

    if (anyIR)
    {
        irDb = irpaul::blendedIRDb (a, b, processor.getEngineParams(), hz, smoothingOctaves);
        const float peak = *std::max_element (irDb.begin(), irDb.end());
        silent = peak < -120.0f;     // the blend points at an empty slot, so the cab path is silent
        for (auto& v : irDb)
            v = silent ? bottomDb - 100.0f : v - peak;
    }
    else
        irDb.assign (hz.size(), 0.0f);

    repaint();
}

juce::Rectangle<float> ResponseScreen::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (padLeft).withTrimmedRight (padRight)
                                     .withTrimmedTop (padTop).withTrimmedBottom (padBottom);
}

float ResponseScreen::xForHz (double f) const
{
    const auto plot = plotArea();
    return plot.getX() + plot.getWidth() * (float) (std::log (f / irpaul::responseLowHz)
                                                    / std::log (irpaul::responseHighHz / irpaul::responseLowHz));
}

float ResponseScreen::yForDb (float db) const
{
    const auto plot = plotArea();
    return plot.getY() + (topDb - juce::jlimit (bottomDb, topDb, db)) / (topDb - bottomDb) * plot.getHeight();
}

float ResponseScreen::pixelsPerDb() const { return plotArea().getHeight() / (topDb - bottomDb); }

float ResponseScreen::curveDbAt (double f) const
{
    const double pos = std::log (f / irpaul::responseLowHz) / std::log (irpaul::responseHighHz / irpaul::responseLowHz)
                       * (double) (hz.size() - 1);
    const auto i = (size_t) juce::jlimit (0.0, (double) hz.size() - 2.0, std::floor (pos));
    const float t = (float) juce::jlimit (0.0, 1.0, pos - (double) i);
    const float a = irDb[i] + eqDb[i], b = irDb[i + 1] + eqDb[i + 1];
    return a + (b - a) * t;
}

juce::Point<float> ResponseScreen::handlePosition (int band) const
{
    const double f = valueOf (handles[(size_t) band].freq);
    // Handles ride on the output curve; with no IR loaded they ride on the EQ curve alone.
    const float db = silent ? 0.0f : curveDbAt (f);
    return { xForHz (f), yForDb (db) };
}

int ResponseScreen::findHandle (juce::Point<float> pos) const
{
    int best = noBand;
    float bestDistance = grabRadius;
    for (int b = 0; b < numBands; ++b)
        if (const float d = handlePosition (b).getDistanceFrom (pos); d < bestDistance)
        {
            bestDistance = d;
            best = b;
        }
    return best;
}

juce::String ResponseScreen::readoutText() const
{
    if (active == noBand)
    {
        if (! anyIR)  return "No IR loaded: the DI passes through and the EQ is not heard";
        if (silent)   return "The blend points at an empty slot, so the cab is silent";
        return "Drag a point to shape the tone";
    }

    const auto& h = handles[(size_t) active];
    juce::String text = h.name + "  " + h.freq->getCurrentValueAsText();
    if (h.gain != nullptr)
        text = h.name + "  " + h.gain->getCurrentValueAsText() + "  " + h.freq->getCurrentValueAsText()
               + "  " + h.q->getCurrentValueAsText();
    return text;
}

void ResponseScreen::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto plot = plotArea();

    g.setGradientFill (juce::ColourGradient (glassTop, bounds.getCentreX(), bounds.getY(),
                                             glassBottom, bounds.getCentreX(), bounds.getBottom(), true));
    g.fillRect (bounds);
    g.setColour (juce::Colours::black);
    g.drawRect (bounds, 1.0f);

    // Grid and scale
    g.setFont (juce::FontOptions (12.0f));
    const std::vector<double> ticks = plot.getWidth() < 480.0f ? std::vector<double> { 100, 1000, 10000 }
                                                               : std::vector<double> { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
    for (double f : ticks)
    {
        const float x = xForHz (f);
        g.setColour (green.withAlpha (0.08f));
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
        g.setColour (label);
        g.drawText (f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f),
                    juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 4.0f, 40.0f, 16.0f), juce::Justification::centred);
    }
    for (float db : { 12.0f, 0.0f, -12.0f, -24.0f, -36.0f })
    {
        const float y = yForDb (db);
        g.setColour (green.withAlpha (db == 0.0f ? 0.19f : 0.08f));
        g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (label);
        g.drawText ((db > 0.0f ? "+" : "") + juce::String ((int) db),
                    juce::Rectangle<float> (0.0f, y - 8.0f, padLeft - 6.0f, 16.0f), juce::Justification::centredRight);
    }

    // Curves
    auto curve = [this] (bool withEQ) {
        juce::Path p;
        for (size_t i = 0; i < hz.size(); ++i)
        {
            const juce::Point<float> pt { xForHz (hz[i]), yForDb (irDb[i] + (withEQ ? eqDb[i] : 0.0f)) };
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        return p;
    };

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());
    if (anyIR && ! silent)
    {
        juce::Path dashed;
        const float dashes[] = { 3.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, curve (false), dashes, 2);
        g.setColour (label);
        g.fillPath (dashed);
    }
    if (! silent)
    {
        const auto out = curve (true);
        auto fill = out;
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setColour (ink.withAlpha (0.08f));
        g.fillPath (fill);
        g.setColour (ink);
        g.strokePath (out, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Live spectrum: band power in dBFS, raised so a guitar at a normal level sits around the curves.
    if (liveVisible && livePower.size() == hz.size())
    {
        constexpr float liveOffsetDb = 24.0f, floorDb = -110.0f;
        juce::Path live;
        bool drawing = false;
        for (size_t i = 0; i < hz.size(); ++i)
        {
            const float db = 10.0f * std::log10 (livePower[i] + 1e-20f);
            if (db < floorDb) { drawing = false; continue; }
            const juce::Point<float> pt { xForHz (hz[i]), yForDb (db + liveOffsetDb) };
            if (drawing) live.lineTo (pt); else live.startNewSubPath (pt);
            drawing = true;
        }
        g.setColour (green.withAlpha (0.75f));
        g.strokePath (live, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved));
    }
    g.restoreState();

    // Handles
    for (int b = 0; b < numBands; ++b)
    {
        const auto pos = handlePosition (b);
        const auto box = juce::Rectangle<float> (handleSize, handleSize).withCentre (pos);
        const bool on = b == active;
        g.setColour (on ? red : well);
        g.fillRect (box);
        g.setColour (on ? red : ink);
        g.drawRect (box, 2.0f);
        g.setColour (on ? juce::Colours::white : ink);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (handles[(size_t) b].label, box, juce::Justification::centred);
    }

    g.setColour (green);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (readoutText(), juce::Rectangle<float> (plot.getX() + 6.0f, 6.0f, bounds.getWidth() - plot.getX() - 12.0f, 20.0f),
                juce::Justification::centredLeft, true);
}

void ResponseScreen::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (findHandle (e.position) != noBand ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void ResponseScreen::mouseExit (const juce::MouseEvent&)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void ResponseScreen::mouseDown (const juce::MouseEvent& e)
{
    const int b = findHandle (e.position);
    if (b == noBand)
        return;

    auto& h = handles[(size_t) b];
    active = b;
    drag = { b, e.position, (double) valueOf (h.freq), h.gain != nullptr ? valueOf (h.gain) : 0.0f };
    h.freqAtt->beginGesture();
    if (h.gainAtt) h.gainAtt->beginGesture();
    repaint();
}

void ResponseScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (drag.band == noBand)
        return;

    auto& h = handles[(size_t) drag.band];
    // Moving across the whole plot spans 20 Hz to 20 kHz, so a drag shifts the frequency by a ratio.
    const double octaves = (e.position.x - drag.start.x) / plotArea().getWidth()
                           * std::log2 (irpaul::responseHighHz / irpaul::responseLowHz);
    const auto& fr = h.freq->getNormalisableRange();
    h.freqAtt->setValueAsPartOfGesture (fr.snapToLegalValue ((float) (drag.startHz * std::pow (2.0, octaves))));

    if (h.gain != nullptr)
    {
        const auto& gr = h.gain->getNormalisableRange();
        h.gainAtt->setValueAsPartOfGesture (gr.snapToLegalValue (drag.startDb + (drag.start.y - e.position.y) / pixelsPerDb()));
    }

    // The attachment doesn't call back for changes it made itself.
    recomputeEQ();
}

void ResponseScreen::mouseUp (const juce::MouseEvent&)
{
    if (drag.band == noBand)
        return;

    auto& h = handles[(size_t) drag.band];
    h.freqAtt->endGesture();
    if (h.gainAtt) h.gainAtt->endGesture();
    drag.band = noBand;
}

void ResponseScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int b = findHandle (e.position);
    if (b == noBand)
        return;

    auto reset = [] (juce::ParameterAttachment* att, juce::RangedAudioParameter* p) {
        if (att != nullptr)
            att->setValueAsCompleteGesture (p->convertFrom0to1 (p->getDefaultValue()));
    };
    auto& h = handles[(size_t) b];
    reset (h.freqAtt.get(), h.freq);
    reset (h.gainAtt.get(), h.gain);
    reset (h.qAtt.get(), h.q);
    active = b;
    recomputeEQ();
}

void ResponseScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const int b = findHandle (e.position);
    if (b != bell1 && b != bell2)
    {
        Component::mouseWheelMove (e, wheel);
        return;
    }

    // Scroll up narrows the bell (higher Q). A mouse wheel moves one step per notch; a trackpad moves smoothly.
    const float steps = wheel.isSmooth ? wheel.deltaY * 4.0f : (wheel.deltaY > 0.0f ? 1.0f : wheel.deltaY < 0.0f ? -1.0f : 0.0f);
    auto& h = handles[(size_t) b];
    const auto& qr = h.q->getNormalisableRange();
    h.qAtt->setValueAsCompleteGesture (qr.snapToLegalValue (valueOf (h.q) * std::pow (1.1f, steps)));
    active = b;
    recomputeEQ();
}
