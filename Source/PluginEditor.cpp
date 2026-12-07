#include "PluginEditor.h"

#include <cmath>

using LNF = EnvelopeLookAndFeel;

//==============================================================================
EnvelopeLookAndFeel::EnvelopeLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TextButton::textColourOffId, dimText);
    setColour (juce::TextButton::textColourOnId, background);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, background);
}

void EnvelopeLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                            float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float trackWidth = juce::jmax (2.5f, radius * 0.14f);
    const float angle = startAngle + pos * (endAngle - startAngle);
    const auto colour = slider.isEnabled() ? slider.findColour (juce::Slider::rotarySliderFillColourId) : dimText;

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius - trackWidth, radius - trackWidth, 0.0f, startAngle, endAngle, true);
    g.setColour (outline);
    g.strokePath (track, juce::PathStrokeType (trackWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path value;
    value.addCentredArc (centre.x, centre.y, radius - trackWidth, radius - trackWidth, 0.0f, startAngle, angle, true);
    g.setColour (colour);
    g.strokePath (value, juce::PathStrokeType (trackWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float knobR = radius - trackWidth * 2.6f;
    g.setColour (panel.brighter (0.15f));
    g.fillEllipse (juce::Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (centre));

    const auto tip = centre.getPointOnCircumference (knobR * 0.8f, angle);
    g.setColour (slider.isEnabled() ? text : dimText);
    g.drawLine ({ centre.getPointOnCircumference (knobR * 0.25f, angle), tip }, 2.0f);
}

void EnvelopeLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    g.setColour (on ? accent : (over || down ? panel.brighter (0.1f) : panel));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? accent : outline);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}

void EnvelopeLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<int> (width, height).toFloat().reduced (0.5f);
    g.setColour (box.isEnabled() ? panel : background);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (outline);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    juce::Path arrow;
    const float ax = (float) width - 16.0f, ay = (float) height * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (box.isEnabled() ? accent : dimText);
    g.fillPath (arrow);
}

//==============================================================================
EnvelopeDisplay::EnvelopeDisplay (EnvelopeAudioProcessor& p) : processor (p)
{
    startTimerHz (60);
}

void EnvelopeDisplay::timerCallback()
{
    // Values come from the audio thread. Never let NaN/Inf or out-of-range numbers reach the
    // renderer: broken geometry can corrupt the GPU (Direct2D) surface of the whole window.
    auto sane = [] (float v, float lo, float hi, float fallback)
    {
        return std::isfinite (v) ? juce::jlimit (lo, hi, v) : fallback;
    };

    bool changed = false;

    const int count = processor.uiTriggerCount.load();
    if (count != lastTriggerCount)
    {
        lastTriggerCount = count;
        flash = 1.0f;
        changed = true;
    }
    else if (flash > 0.0f)
    {
        flash *= 0.85f;
        if (flash < 0.01f)
            flash = 0.0f; // stop decaying into denormals and stop repainting
        changed = true;
    }

    const float newLevel = sane (processor.uiEnvelopeLevel.load(), 0.0f, 1.0f, 1.0f);
    const float newMs    = sane (processor.uiMsSinceTrigger.load(), 0.0f, 1.0e7f, 1.0e7f);
    const float newInput = sane (processor.uiInputLevel.load(), 0.0f, 16.0f, 0.0f);

    auto moved = [] (float a, float b, float eps) { return std::abs (a - b) > eps; };
    // The playhead only matters while it is inside the visible window.
    const float windowMs = getWindowMs();
    const bool playheadVisible = newMs <= windowMs || msSinceTrigger <= windowMs;
    changed = changed || moved (newLevel, level, 1.0e-4f)
                      || (playheadVisible && moved (newMs, msSinceTrigger, 0.05f))
                      || moved (newInput, inputLevel, 1.0e-5f);

    level = newLevel;
    msSinceTrigger = newMs;
    inputLevel = newInput;

    // Parameter changes (knobs, automation, mode) also change the drawing.
    const auto settings = processor.getEnvelopeSettings();
    const float depth = processor.apvts.getRawParameterValue (ParamIDs::depth)->load();
    const float mode  = processor.apvts.getRawParameterValue (ParamIDs::mode)->load();
    const float thr   = processor.apvts.getRawParameterValue (ParamIDs::threshold)->load();
    const float step  = (float) processor.getStepLengthMs();
    const std::array<float, 9> snapshot { settings.attackMs, settings.holdMs, settings.decayMs, settings.sustain,
                                           settings.curve, depth, mode, thr, step };
    if (snapshot != lastSnapshot)
    {
        lastSnapshot = snapshot;
        changed = true;
    }

    if (changed)
        repaint();
}

float EnvelopeDisplay::getWindowMs() const
{
    // Time window shown: one grid step in sync mode, otherwise the envelope length + some sustain.
    const auto settings = processor.getEnvelopeSettings();
    const bool sync = processor.apvts.getRawParameterValue (ParamIDs::mode)->load() < 0.5f;
    const float shapeMs = settings.attackMs + settings.holdMs + settings.decayMs;
    const float windowMs = sync ? (float) processor.getStepLengthMs()
                                : juce::jmax (50.0f, shapeMs * 1.25f);
    return std::isfinite (windowMs) && windowMs > 0.0f ? windowMs : 1000.0f;
}

void EnvelopeDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (LNF::panel);
    g.fillRoundedRectangle (bounds, 6.0f);

    auto plot = bounds.reduced (14.0f, 16.0f);
    plot.removeFromRight (26.0f); // room for the gain meter

    const auto settings = processor.getEnvelopeSettings();
    const float depth = processor.apvts.getRawParameterValue (ParamIDs::depth)->load();
    const int mode = juce::roundToInt (processor.apvts.getRawParameterValue (ParamIDs::mode)->load());
    const bool sync = mode == (int) TriggerMode::TempoSync;

    const float windowMs = getWindowMs();

    // grid lines
    g.setColour (LNF::outline);
    for (int i = 1; i < 4; ++i)
    {
        const float x = plot.getX() + plot.getWidth() * (float) i / 4.0f;
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        const float y = plot.getY() + plot.getHeight() * (float) i / 4.0f;
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
    }

    auto gainToY = [&] (float gain) { return plot.getBottom() - gain * plot.getHeight(); };

    juce::Path curve, fill;
    const int points = juce::jmax (2, (int) plot.getWidth());
    for (int i = 0; i <= points; ++i)
    {
        const float t = (float) i / (float) points;
        const float e = env::EnvelopeGenerator::evaluate (settings, t * windowMs);
        float gain = 1.0f - depth * (1.0f - e);
        gain = std::isfinite (gain) ? juce::jlimit (0.0f, 1.0f, gain) : 1.0f;
        const float x = plot.getX() + t * plot.getWidth();
        const float y = gainToY (gain);
        if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, plot.getBottom()); }
        else        curve.lineTo (x, y);
        fill.lineTo (x, y);
    }
    fill.lineTo (plot.getRight(), plot.getBottom());
    fill.closeSubPath();

    g.setGradientFill (juce::ColourGradient (LNF::accent.withAlpha (0.35f), plot.getX(), plot.getY(),
                                             LNF::accent.withAlpha (0.02f), plot.getX(), plot.getBottom(), false));
    g.fillPath (fill);
    g.setColour (LNF::accent);
    g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // playhead
    if (msSinceTrigger <= windowMs)
    {
        const float x = plot.getX() + (msSinceTrigger / windowMs) * plot.getWidth();
        g.setColour (LNF::accent2.withAlpha (0.6f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (LNF::accent2);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ x, gainToY (level) }));
    }

    // trigger flash + gain meter
    auto meter = bounds.reduced (14.0f, 16.0f).removeFromRight (12.0f);
    g.setColour (LNF::outline);
    g.fillRoundedRectangle (meter, 3.0f);
    g.setColour (LNF::accent2);
    g.fillRoundedRectangle (meter.withTop (gainToY (level)), 3.0f);

    auto led = juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ meter.getCentreX(), bounds.getY() + 8.0f });
    g.setColour (LNF::accent.withAlpha (0.15f + 0.85f * flash));
    g.fillEllipse (led.reduced (1.5f));

    // labels
    g.setFont (juce::FontOptions (11.0f));
    g.setColour (LNF::dimText);
    const auto windowText = windowMs < 1000.0f ? juce::String (juce::roundToInt (windowMs)) + " ms"
                                               : juce::String (windowMs / 1000.0f, 2) + " s";
    g.drawText (sync ? "1 step = " + windowText : windowText, plot.toNearestInt().removeFromBottom (14),
                juce::Justification::bottomRight);

    if (mode == (int) TriggerMode::Transient)
    {
        // input level of the detector, as a thin bar at the bottom
        const float db = juce::Decibels::gainToDecibels (inputLevel, -70.0f);
        const float w = juce::jmap (db, -70.0f, 0.0f, 0.0f, plot.getWidth());
        const float thrDb = processor.apvts.getRawParameterValue (ParamIDs::threshold)->load();
        const float thrX = plot.getX() + juce::jmap (juce::jlimit (-70.0f, 0.0f, thrDb), -70.0f, 0.0f, 0.0f, plot.getWidth());
        auto bar = juce::Rectangle<float> (plot.getX(), bounds.getBottom() - 9.0f, plot.getWidth(), 4.0f);
        g.setColour (LNF::outline);
        g.fillRect (bar);
        g.setColour (LNF::accent2.withAlpha (0.8f));
        g.fillRect (bar.withWidth (juce::jlimit (0.0f, plot.getWidth(), w)));
        g.setColour (LNF::text);
        g.fillRect (juce::Rectangle<float> (thrX - 1.0f, bar.getY() - 2.0f, 2.0f, 8.0f));
    }
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramID, const juce::String& text)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 16);
    slider.setColour (juce::Slider::rotarySliderFillColourId, LNF::accent);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxTextColourId, LNF::text);
    addAndMakeVisible (slider);

    label.setText (text.toUpperCase(), juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    label.setMinimumHorizontalScale (0.9f);
    label.setColour (juce::Label::textColourId, LNF::dimText);
    addAndMakeVisible (label);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramID, slider);

    if (auto* p = state.getParameter (paramID))
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (16));
    slider.setBounds (r);
}

//==============================================================================
EnvelopeAudioProcessorEditor::EnvelopeAudioProcessorEditor (EnvelopeAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), display (p),
      attack (p.apvts, ParamIDs::attack, "Attack"),
      hold (p.apvts, ParamIDs::hold, "Hold"),
      decay (p.apvts, ParamIDs::decay, "Decay"),
      sustain (p.apvts, ParamIDs::sustain, "Sustain"),
      curve (p.apvts, ParamIDs::curve, "Curve"),
      depth (p.apvts, ParamIDs::depth, "Depth"),
      threshold (p.apvts, ParamIDs::threshold, "Threshold"),
      sensitivity (p.apvts, ParamIDs::sensitivity, "Sensitivity"),
      retrigger (p.apvts, ParamIDs::retrigger, "Retrigger"),
      output (p.apvts, ParamIDs::output, "Output"),
      midiNote (p.apvts, ParamIDs::midiNote, "Note"),
      midiVelocity (p.apvts, ParamIDs::midiVelocity, "Velocity")
{
    setLookAndFeel (&lnf);

    for (auto* b : { &syncButton, &transientButton, &midiButton })
    {
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }
    auto setMode = [this] (int m)
    {
        if (auto* param = processor.apvts.getParameter (ParamIDs::mode))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) m));
            param->endChangeGesture();
        }
        updateModeUI();
    };
    syncButton.onClick      = [setMode] { setMode (0); };
    transientButton.onClick = [setMode] { setMode (1); };
    midiButton.onClick      = [setMode] { setMode (2); };

    for (auto& d : divisions)
        divisionBox.addItem (d.name, divisionBox.getNumItems() + 1);
    divisionBox.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (divisionBox);
    divisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.apvts, ParamIDs::division, divisionBox);

    bpmLabel.setJustificationType (juce::Justification::centredRight);
    bpmLabel.setFont (juce::FontOptions (12.0f));
    bpmLabel.setColour (juce::Label::textColourId, LNF::dimText);
    addAndMakeVisible (bpmLabel);

    addAndMakeVisible (display);

    for (auto* k : { &attack, &hold, &decay, &sustain, &curve, &depth, &threshold, &sensitivity, &retrigger, &output })
        addAndMakeVisible (*k);
    addChildComponent (midiNote);
    addChildComponent (midiVelocity);
    for (auto* k : { &threshold, &sensitivity, &retrigger, &midiNote, &midiVelocity })
        k->slider.setColour (juce::Slider::rotarySliderFillColourId, LNF::accent2);

    setSize (840, 470);
    updateModeUI();
    startTimerHz (10);
}

void EnvelopeAudioProcessorEditor::parentHierarchyChanged()
{
    AudioProcessorEditor::parentHierarchyChanged();
   #if JUCE_WINDOWS
    // JUCE 8 renders with Direct2D on Windows by default. Inside some hosts (FL Studio) its swap
    // chain can get out of sync after running for a while, which shows up as glitches across the
    // whole plug-in window. The software renderer is plenty fast for this UI and is stable.
    if (auto* peer = getPeer())
        if (peer->getCurrentRenderingEngine() != 0 && peer->getAvailableRenderingEngines().size() > 1)
            peer->setCurrentRenderingEngine (0);
   #endif
}

EnvelopeAudioProcessorEditor::~EnvelopeAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void EnvelopeAudioProcessorEditor::timerCallback()
{
    updateModeUI();
    const bool playing = processor.uiHostPlaying.load();
    bpmLabel.setText (juce::String (processor.uiBpm.load(), 1) + " BPM" + (playing ? "  \xe2\x96\xb6" : "  \xe2\x96\xa0"),
                      juce::dontSendNotification);
}

void EnvelopeAudioProcessorEditor::updateModeUI()
{
    const int mode = juce::roundToInt (processor.apvts.getRawParameterValue (ParamIDs::mode)->load());
    if (mode == shownMode)
        return;
    shownMode = mode;

    const bool sync = mode == (int) TriggerMode::TempoSync;
    const bool midi = mode == (int) TriggerMode::Midi;
    syncButton.setToggleState (sync, juce::dontSendNotification);
    transientButton.setToggleState (mode == (int) TriggerMode::Transient, juce::dontSendNotification);
    midiButton.setToggleState (midi, juce::dontSendNotification);
    divisionBox.setEnabled (sync);

    for (auto* k : { &threshold, &sensitivity, &retrigger })
    {
        k->setVisible (! midi);
        k->setEnabled (! sync);
        k->setAlpha (sync ? 0.45f : 1.0f);
    }
    for (auto* k : { &midiNote, &midiVelocity })
        k->setVisible (midi);

    repaint (detectionSection);
}

void EnvelopeAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (LNF::background);

    g.setColour (LNF::text);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("ENVELOPE", 20, 14, 200, 30, juce::Justification::centredLeft);

    auto drawSection = [&] (juce::Rectangle<int> r, const juce::String& title, juce::Colour c)
    {
        g.setColour (LNF::panel.withAlpha (0.6f));
        g.fillRoundedRectangle (r.toFloat(), 6.0f);
        g.setColour (c);
        g.fillRect (r.getX() + 10, r.getY() + 10, 3, 12);
        g.setColour (LNF::dimText);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (title, r.getX() + 18, r.getY() + 8, r.getWidth() - 20, 16, juce::Justification::centredLeft);
    };
    drawSection (envelopeSection, "SHAPE", LNF::accent);
    drawSection (detectionSection, shownMode == (int) TriggerMode::Midi ? "MIDI TRIGGER" : "NOTE DETECTION", LNF::accent2);
    drawSection (outputSection, "OUT", LNF::text);
}

void EnvelopeAudioProcessorEditor::resized()
{
    auto r = getLocalBounds().reduced (16);

    auto header = r.removeFromTop (38);
    header.removeFromLeft (150);
    bpmLabel.setBounds (header.removeFromRight (120));
    header.removeFromRight (10);
    divisionBox.setBounds (header.removeFromRight (100).reduced (0, 5));
    header.removeFromRight (16);
    midiButton.setBounds (header.removeFromRight (70).reduced (0, 5));
    header.removeFromRight (4);
    transientButton.setBounds (header.removeFromRight (110).reduced (0, 5));
    header.removeFromRight (4);
    syncButton.setBounds (header.removeFromRight (110).reduced (0, 5));

    r.removeFromTop (8);
    display.setBounds (r.removeFromTop (190));
    r.removeFromTop (12);

    auto bottom = r;
    envelopeSection = bottom.removeFromLeft (6 * 70 + 16);
    bottom.removeFromLeft (10);
    outputSection = bottom.removeFromRight (90);
    bottom.removeFromRight (10);
    detectionSection = bottom;

    auto layoutKnobs = [] (juce::Rectangle<int> area, std::initializer_list<Knob*> knobs)
    {
        area = area.withTrimmedTop (28).reduced (8, 6);
        const int w = area.getWidth() / (int) knobs.size();
        for (auto* k : knobs)
            k->setBounds (area.removeFromLeft (w));
    };
    layoutKnobs (envelopeSection, { &attack, &hold, &decay, &sustain, &curve, &depth });
    layoutKnobs (detectionSection, { &threshold, &sensitivity, &retrigger });
    {
        // MIDI knobs share the detection section; keep them the same size as the detection knobs.
        auto area = detectionSection.withTrimmedTop (28).reduced (8, 6);
        const int w = area.getWidth() / 3;
        area = area.withSizeKeepingCentre (2 * w, area.getHeight());
        midiNote.setBounds (area.removeFromLeft (w));
        midiVelocity.setBounds (area.removeFromLeft (w));
    }
    layoutKnobs (outputSection, { &output });
}
