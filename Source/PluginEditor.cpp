#include "PluginEditor.h"

#include <algorithm>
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
    setRepaintsOnMouseActivity (false); // only repaint when the hovered handle actually changes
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

    // Parameter changes (knobs, automation, mode, dragging the curve) also change the drawing.
    const auto settings = processor.getEnvelopeSettings();
    const float depth = processor.apvts.getRawParameterValue (ParamIDs::depth)->load();
    const float mode  = processor.apvts.getRawParameterValue (ParamIDs::mode)->load();
    const float thr   = processor.apvts.getRawParameterValue (ParamIDs::threshold)->load();
    const float step  = (float) processor.getStepLengthMs();
    const float stepQ = (float) processor.getStepInQuarters();
    const std::array<float, 10> snapshot { settings.attackMs, settings.holdMs, settings.decayMs, settings.sustain,
                                            settings.curve, depth, mode, thr, step, stepQ };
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
    // While dragging in Transient/MIDI mode the window would otherwise rescale under the mouse.
    if (dragging != Target::None && dragWindowMs > 0.0f)
        return dragWindowMs;

    // Time window shown: one grid step in sync mode, otherwise the envelope length + some sustain.
    const auto settings = processor.getEnvelopeSettings();
    const bool sync = processor.apvts.getRawParameterValue (ParamIDs::mode)->load() < 0.5f;
    const float shapeMs = settings.attackMs + settings.holdMs + settings.decayMs;
    const float windowMs = sync ? (float) processor.getStepLengthMs()
                                : juce::jmax (50.0f, shapeMs * 1.25f);
    return std::isfinite (windowMs) && windowMs > 0.0f ? windowMs : 1000.0f;
}

juce::Rectangle<float> EnvelopeDisplay::getPlotArea() const
{
    auto plot = getLocalBounds().toFloat().reduced (14.0f, 16.0f);
    plot.removeFromRight (26.0f); // room for the gain meter
    return plot;
}

//==============================================================================
std::vector<EnvelopeDisplay::GridLevel> EnvelopeDisplay::getGridLevels (double stepQuarters, bool triplet, double barQuarters)
{
    std::vector<GridLevel> candidates;

    // Bars (only when the step spans several bars)
    for (int bars : { 2, 1 })
        candidates.push_back ({ bars * barQuarters, bars == 1 ? juce::String ("1 Bar") : juce::String (bars) + " Bars" });

    // Note values: straight or triplet, following the selected division
    for (int den : { 2, 4, 8, 16, 32, 64 })
    {
        const double q = 4.0 / den;
        if (triplet)
            candidates.push_back ({ q * 2.0 / 3.0, "1/" + juce::String (den) + "T" });
        else
            candidates.push_back ({ q, "1/" + juce::String (den) });
    }

    std::vector<GridLevel> levels;
    for (auto& c : candidates)
    {
        if (c.quarters <= 0.0 || c.quarters >= stepQuarters - 1.0e-6)
            continue;
        // In 4/4 "1/1" and "1 Bar" would be the same line; keep the first (bar) one.
        const bool duplicate = std::any_of (levels.begin(), levels.end(),
                                            [&] (const GridLevel& l) { return std::abs (l.quarters - c.quarters) < 1.0e-6; });
        if (! duplicate)
            levels.push_back (c);
    }

    std::sort (levels.begin(), levels.end(), [] (const GridLevel& a, const GridLevel& b) { return a.quarters > b.quarters; });
    return levels;
}

namespace
{
    constexpr float minLinePx  = 7.0f;   // finer grids than this are not drawn
    constexpr float minLabelPx = 26.0f;  // levels get a label once their lines are this far apart
    constexpr float handleRadius = 5.0f;
    constexpr float hitRadius = 10.0f;

    bool isMultipleOf (double value, double step)
    {
        const double r = std::fmod (value, step);
        return r < 1.0e-6 || step - r < 1.0e-6;
    }

    struct SyncInfo
    {
        bool sync = false;
        double stepQ = 1.0;
        bool triplet = false;
        double barQ = 4.0;
    };

    SyncInfo getSyncInfo (EnvelopeAudioProcessor& p)
    {
        SyncInfo info;
        info.sync = juce::roundToInt (p.apvts.getRawParameterValue (ParamIDs::mode)->load()) == (int) TriggerMode::TempoSync;
        info.stepQ = p.getStepInQuarters();
        const auto index = juce::jlimit (0, (int) divisions.size() - 1,
                                         (int) p.apvts.getRawParameterValue (ParamIDs::division)->load());
        const auto& d = divisions[(size_t) index];
        info.triplet = juce::String (d.name).endsWithChar ('T');
        info.barQ = d.bars > 0.0 ? info.stepQ / d.bars : 4.0;
        if (! std::isfinite (info.stepQ) || info.stepQ <= 0.0) info.stepQ = 1.0;
        if (! std::isfinite (info.barQ) || info.barQ <= 0.0) info.barQ = 4.0;
        return info;
    }
}

void EnvelopeDisplay::drawNoteGrid (juce::Graphics& g, const juce::Rectangle<float>& plot, const juce::Rectangle<float>& bounds)
{
    const auto info = getSyncInfo (processor);
    auto levels = getGridLevels (info.stepQ, info.triplet, info.barQ);

    // keep only levels whose lines are far enough apart to read
    levels.erase (std::remove_if (levels.begin(), levels.end(), [&] (const GridLevel& l)
                  { return (float) (l.quarters / info.stepQ) * plot.getWidth() < minLinePx; }), levels.end());
    if (levels.size() > 4)
        levels.resize (4); // more than four nested levels just looks busy

    // Draw from fine to coarse; each line is drawn once, in the style of the coarsest level it belongs to.
    for (int li = (int) levels.size() - 1; li >= 0; --li)
    {
        const auto& lvl = levels[(size_t) li];
        const float alpha = li == 0 ? 0.55f : li == 1 ? 0.36f : li == 2 ? 0.22f : 0.13f;
        g.setColour (LNF::dimText.withAlpha (alpha));

        for (int k = 1; k * lvl.quarters < info.stepQ - 1.0e-6; ++k)
        {
            const double pos = k * lvl.quarters;
            bool coarser = false;
            for (int c = 0; c < li && ! coarser; ++c)
                coarser = isMultipleOf (pos, levels[(size_t) c].quarters);
            if (coarser)
                continue;

            const float x = plot.getX() + (float) (pos / info.stepQ) * plot.getWidth();
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
        }
    }

    // Labels sit in the strip above the plot, on the first line of each level (1/2 at half, 1/4 at a quarter, ...).
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    juce::Array<juce::Rectangle<float>> used;
    for (size_t li = 0; li < levels.size(); ++li)
    {
        const auto& lvl = levels[li];
        if ((float) (lvl.quarters / info.stepQ) * plot.getWidth() < minLabelPx)
            break;

        const float x = plot.getX() + (float) (lvl.quarters / info.stepQ) * plot.getWidth();
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), lvl.name) + 6.0f;
        auto r = juce::Rectangle<float> (w, plot.getY() - bounds.getY() - 2.0f)
                     .withCentre ({ x, (bounds.getY() + plot.getY()) * 0.5f });
        r = r.withX (juce::jlimit (plot.getX(), plot.getRight() - w, r.getX()));

        bool overlaps = false;
        for (auto& u : used)
            overlaps = overlaps || u.intersects (r);
        if (overlaps)
            continue;
        used.add (r);

        g.setColour (LNF::dimText.withAlpha (li == 0 ? 1.0f : li == 1 ? 0.8f : 0.6f));
        g.drawText (lvl.name, r, juce::Justification::centred, false);
    }
}

std::vector<double> EnvelopeDisplay::getSnapTimesMs (float windowMs) const
{
    std::vector<double> times;
    const auto info = getSyncInfo (processor);
    if (! info.sync)
        return times;

    const auto levels = getGridLevels (info.stepQ, info.triplet, info.barQ);
    const auto plotW = getPlotArea().getWidth();
    for (size_t li = 0; li < levels.size() && li < 4; ++li)
    {
        const auto& l = levels[li];
        if ((float) (l.quarters / info.stepQ) * plotW < minLinePx)
            break;
        for (int k = 1; k * l.quarters < info.stepQ - 1.0e-6; ++k)
            times.push_back (k * l.quarters / info.stepQ * windowMs);
    }
    times.push_back (windowMs); // end of the step
    return times;
}

//==============================================================================
juce::Point<float> EnvelopeDisplay::getHandlePosition (Target t, const juce::Rectangle<float>& plot, float windowMs) const
{
    const auto s = processor.getEnvelopeSettings();
    const float depth = processor.apvts.getRawParameterValue (ParamIDs::depth)->load();
    auto timeToX = [&] (float ms)
    {
        // Handles beyond the window stay pinned to its right edge so they can still be grabbed.
        return plot.getX() + juce::jlimit (0.0f, 1.0f, ms / windowMs) * plot.getWidth();
    };
    auto gainToY = [&] (float e) { return plot.getBottom() - (1.0f - depth * (1.0f - e)) * plot.getHeight(); };

    switch (t)
    {
        case Target::Attack:       return { timeToX (s.attackMs), gainToY (1.0f) };
        case Target::Hold:         return { timeToX (s.attackMs + s.holdMs), gainToY (1.0f) };
        case Target::DecaySustain: return { timeToX (s.attackMs + s.holdMs + s.decayMs), gainToY (s.sustain) };
        case Target::Curve:
        {
            const float ms = s.attackMs + s.holdMs + s.decayMs * 0.5f;
            return { timeToX (ms), gainToY (env::EnvelopeGenerator::evaluate (s, ms)) };
        }
        case Target::None: break;
    }
    return {};
}

EnvelopeDisplay::Target EnvelopeDisplay::findTarget (juce::Point<float> pos) const
{
    const auto plot = getPlotArea();
    const float windowMs = getWindowMs();

    Target best = Target::None;
    float bestDist = hitRadius;
    // Order matters for ties: when hold is 0 the hold handle sits on the attack handle; take hold
    // (a drag to the left is turned into an attack drag in mouseDrag).
    for (auto t : { Target::DecaySustain, Target::Hold, Target::Attack, Target::Curve })
    {
        const float d = getHandlePosition (t, plot, windowMs).getDistanceFrom (pos);
        if (d < bestDist)
        {
            bestDist = d;
            best = t;
        }
    }
    if (best != Target::None)
        return best;

    // Anywhere close to the decay segment bends the curve.
    const auto s = processor.getEnvelopeSettings();
    const float depth = processor.apvts.getRawParameterValue (ParamIDs::depth)->load();
    const float ms = (pos.x - plot.getX()) / plot.getWidth() * windowMs;
    const float decayStart = s.attackMs + s.holdMs;
    if (ms > decayStart && ms < decayStart + s.decayMs)
    {
        const float gain = 1.0f - depth * (1.0f - env::EnvelopeGenerator::evaluate (s, ms));
        const float y = plot.getBottom() - gain * plot.getHeight();
        if (std::abs (y - pos.y) < 14.0f)
            return Target::Curve;
    }
    return Target::None;
}

void EnvelopeDisplay::setHovered (Target t)
{
    if (t == hovered)
        return;
    hovered = t;
    switch (t)
    {
        case Target::Attack:
        case Target::Hold:         setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); break;
        case Target::DecaySustain: setMouseCursor (juce::MouseCursor::UpDownLeftRightResizeCursor); break;
        case Target::Curve:        setMouseCursor (juce::MouseCursor::UpDownResizeCursor); break;
        case Target::None:         setMouseCursor (juce::MouseCursor::NormalCursor); break;
    }
    repaint();
}

juce::StringArray EnvelopeDisplay::paramsFor (Target t) const
{
    switch (t)
    {
        case Target::Attack:       return { ParamIDs::attack };
        case Target::Hold:         return { ParamIDs::hold };
        case Target::DecaySustain: return { ParamIDs::decay, ParamIDs::sustain };
        case Target::Curve:        return { ParamIDs::curve };
        case Target::None:         break;
    }
    return {};
}

void EnvelopeDisplay::setParam (const char* id, float value)
{
    if (auto* p = processor.apvts.getParameter (id))
    {
        const float norm = p->convertTo0to1 (value);
        if (std::isfinite (norm) && std::abs (norm - p->getValue()) > 1.0e-7f)
            p->setValueNotifyingHost (norm);
    }
}

void EnvelopeDisplay::mouseMove (const juce::MouseEvent& e)
{
    setHovered (findTarget (e.position));
}

void EnvelopeDisplay::mouseExit (const juce::MouseEvent&)
{
    if (dragging == Target::None)
        setHovered (Target::None);
}

void EnvelopeDisplay::mouseDown (const juce::MouseEvent& e)
{
    const auto t = findTarget (e.position);
    if (t == Target::None || e.mods.isPopupMenu())
        return;

    dragWindowMs = getWindowMs();
    dragStart = processor.getEnvelopeSettings();
    dragStartDepth = processor.apvts.getRawParameterValue (ParamIDs::depth)->load();
    dragging = t;
    setHovered (t);
    for (auto& id : paramsFor (t))
        if (auto* p = processor.apvts.getParameter (id))
            p->beginChangeGesture();
}

void EnvelopeDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == Target::None)
        return;

    const auto plot = getPlotArea();
    const bool fine = e.mods.isShiftDown();
    const float scale = fine ? 0.1f : 1.0f;
    const float dx = (float) e.getDistanceFromDragStartX() * scale;
    const float dy = (float) e.getDistanceFromDragStartY() * scale;
    const float msPerPx = dragWindowMs / plot.getWidth();

    // hold handle on top of attack (hold = 0) and dragged left: that's an attack drag
    if (dragging == Target::Hold && dragStart.holdMs < 0.5f && dx < 0.0f)
    {
        if (auto* p = processor.apvts.getParameter (ParamIDs::hold)) p->endChangeGesture();
        if (auto* p = processor.apvts.getParameter (ParamIDs::attack)) p->beginChangeGesture();
        dragging = Target::Attack;
        setHovered (Target::Attack);
    }

    // Time of the dragged handle; in sync mode it snaps to note-value lines (hold Shift to avoid).
    auto handleTime = [&] (float startMs)
    {
        // A handle pinned at the right edge (value beyond the window) moves on from the edge
        // when dragged left, so the drag follows the mouse.
        double ms = (startMs > dragWindowMs && dx < 0.0f ? dragWindowMs : startMs) + dx * msPerPx;
        if (! fine)
        {
            const double snapMs = 5.0 * msPerPx;
            for (auto t : getSnapTimesMs (dragWindowMs))
                if (std::abs (t - ms) < snapMs)
                {
                    ms = t;
                    break;
                }
        }
        return (float) ms;
    };

    const auto& s = dragStart;
    switch (dragging)
    {
        case Target::Attack:
            setParam (ParamIDs::attack, handleTime (s.attackMs));
            break;
        case Target::Hold:
            setParam (ParamIDs::hold, handleTime (s.attackMs + s.holdMs) - s.attackMs);
            break;
        case Target::DecaySustain:
        {
            setParam (ParamIDs::decay, handleTime (s.attackMs + s.holdMs + s.decayMs) - s.attackMs - s.holdMs);
            // vertical: sustain. The curve is drawn scaled by depth, so undo that for a 1:1 feel.
            const float dGain = -dy / plot.getHeight();
            setParam (ParamIDs::sustain, juce::jlimit (0.0f, 1.0f, s.sustain + dGain / juce::jmax (0.1f, dragStartDepth)));
            break;
        }
        case Target::Curve:
            // pull the segment down = faster drop (positive curve), up = rounder
            setParam (ParamIDs::curve, juce::jlimit (-1.0f, 1.0f, s.curve + dy / (plot.getHeight() * 0.5f)));
            break;
        case Target::None:
            break;
    }
}

void EnvelopeDisplay::mouseUp (const juce::MouseEvent& e)
{
    if (dragging == Target::None)
        return;

    for (auto& id : paramsFor (dragging))
        if (auto* p = processor.apvts.getParameter (id))
            p->endChangeGesture();
    dragging = Target::None;
    dragWindowMs = 0.0f;
    hovered = Target::None;
    setHovered (findTarget (e.position));
    repaint();
}

void EnvelopeDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    // reset the parameters of the clicked handle
    for (auto& id : paramsFor (findTarget (e.position)))
        if (auto* p = processor.apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
}

//==============================================================================
void EnvelopeDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (LNF::panel);
    g.fillRoundedRectangle (bounds, 6.0f);

    const auto plot = getPlotArea();

    const auto settings = processor.getEnvelopeSettings();
    const float depth = processor.apvts.getRawParameterValue (ParamIDs::depth)->load();
    const int mode = juce::roundToInt (processor.apvts.getRawParameterValue (ParamIDs::mode)->load());
    const bool sync = mode == (int) TriggerMode::TempoSync;

    const float windowMs = getWindowMs();

    // grid lines
    g.setColour (LNF::outline);
    for (int i = 1; i < 4; ++i)
    {
        const float y = plot.getY() + plot.getHeight() * (float) i / 4.0f;
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        if (! sync)
        {
            const float x = plot.getX() + plot.getWidth() * (float) i / 4.0f;
            g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        }
    }
    if (sync)
        drawNoteGrid (g, plot, bounds);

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
    g.strokePath (curve, juce::PathStrokeType (hovered == Target::Curve ? 3.0f : 2.0f,
                                               juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // edit handles: small rings on the curve, filled when hovered/dragged
    for (auto t : { Target::Attack, Target::Hold, Target::DecaySustain, Target::Curve })
    {
        if (t == Target::Hold && settings.holdMs < 0.5f && hovered != Target::Hold)
            continue; // sits on the attack handle
        const auto pos = getHandlePosition (t, plot, windowMs);
        const bool active = hovered == t;
        const float r = t == Target::Curve ? handleRadius - 1.5f : handleRadius;
        auto ring = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos);
        g.setColour (active ? LNF::accent : LNF::panel);
        g.fillEllipse (ring);
        g.setColour (active ? LNF::text : LNF::accent);
        g.drawEllipse (ring, 1.5f);
    }

    // value read-out while dragging / hovering
    if (hovered != Target::None)
    {
        juce::String readout;
        for (auto& id : paramsFor (hovered))
            if (auto* p = processor.apvts.getParameter (id))
                readout << (readout.isEmpty() ? "" : "   ") << p->getName (20) << " " << p->getCurrentValueAsText();

        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        const auto pos = getHandlePosition (hovered, plot, windowMs);
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), readout) + 12.0f;
        auto box = juce::Rectangle<float> (w, 18.0f).withCentre ({ pos.x, pos.y + (pos.y < plot.getCentreY() ? 18.0f : -18.0f) });
        box = box.withX (juce::jlimit (plot.getX(), plot.getRight() - w, box.getX()));
        g.setColour (LNF::background.withAlpha (0.85f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (LNF::text);
        g.drawText (readout, box, juce::Justification::centred, false);
    }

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
