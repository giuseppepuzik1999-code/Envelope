#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

#include "PluginProcessor.h"

/** Colours and knob drawing for the plug-in. */
class EnvelopeLookAndFeel : public juce::LookAndFeel_V4
{
public:
    static inline const juce::Colour background { 0xff15171c };
    static inline const juce::Colour panel      { 0xff1e2129 };
    static inline const juce::Colour outline    { 0xff2c303b };
    static inline const juce::Colour text       { 0xffd9dce3 };
    static inline const juce::Colour dimText    { 0xff7d8394 };
    static inline const juce::Colour accent     { 0xffff8a3d };  // warm orange
    static inline const juce::Colour accent2    { 0xff4fd1c5 };  // teal

    EnvelopeLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool, int, int, int, int, juce::ComboBox&) override;
};

/** Shows the envelope shape, a playhead and the current gain.
    The shape can be edited directly: drag the handles to change attack / hold / decay / sustain,
    drag the decay segment up or down to bend it (curve). Shift = fine, double-click = reset. */
class EnvelopeDisplay : public juce::Component, private juce::Timer
{
public:
    explicit EnvelopeDisplay (EnvelopeAudioProcessor&);
    void paint (juce::Graphics&) override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    /** A note-value grid level shown in Tempo Sync mode (e.g. "1/8" every 0.5 quarters). */
    struct GridLevel
    {
        double quarters;
        juce::String name;
    };

    /** Grid levels that fit inside one step, coarsest first. Public for tests. */
    static std::vector<GridLevel> getGridLevels (double stepQuarters, bool triplet, double barQuarters);

private:
    enum class Target { None, Attack, Hold, DecaySustain, Curve };

    void timerCallback() override;
    float getWindowMs() const;
    juce::Rectangle<float> getPlotArea() const;
    juce::Point<float> getHandlePosition (Target, const juce::Rectangle<float>& plot, float windowMs) const;
    Target findTarget (juce::Point<float>) const;
    void setHovered (Target);
    std::vector<double> getSnapTimesMs (float windowMs) const;
    void drawNoteGrid (juce::Graphics&, const juce::Rectangle<float>& plot, const juce::Rectangle<float>& bounds);
    void setParam (const char* id, float value);
    juce::StringArray paramsFor (Target) const;

    EnvelopeAudioProcessor& processor;
    int lastTriggerCount = 0;
    float flash = 0.0f;
    float level = 1.0f;
    float msSinceTrigger = 0.0f;
    float inputLevel = 0.0f;
    std::array<float, 10> lastSnapshot {};

    // editing state
    Target hovered = Target::None, dragging = Target::None;
    float dragWindowMs = 0.0f;                     // window is frozen while dragging (non-sync modes)
    env::EnvelopeGenerator::Settings dragStart;    // settings when the drag began
    float dragStartDepth = 1.0f;
};

/** Rotary slider with a fine mode: hold Shift while dragging (or use the mouse wheel) for 10x finer steps. */
class FineSlider : public juce::Slider
{
public:
    void mouseDown (const juce::MouseEvent& e) override
    {
        setMouseDragSensitivity (e.mods.isShiftDown() ? 2500 : 250);
        juce::Slider::mouseDown (e);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (e.mods.isShiftDown())
        {
            auto d = w;
            d.deltaX *= 0.1f;
            d.deltaY *= 0.1f;
            juce::Slider::mouseWheelMove (e, d);
            return;
        }
        juce::Slider::mouseWheelMove (e, w);
    }
};

/** A labelled rotary knob attached to a parameter. Double-click resets it, Shift-drag is fine adjustment. */
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramID, const juce::String& label);
    void resized() override;

    FineSlider slider;
    juce::Label label;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class EnvelopeAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit EnvelopeAudioProcessorEditor (EnvelopeAudioProcessor&);
    ~EnvelopeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    void timerCallback() override;
    void updateModeUI();

    EnvelopeAudioProcessor& processor;
    EnvelopeLookAndFeel lnf;

    juce::TextButton syncButton { "TEMPO SYNC" }, transientButton { "TRANSIENT" }, midiButton { "MIDI" };
    juce::ComboBox divisionBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> divisionAttachment;
    juce::Label bpmLabel;

    EnvelopeDisplay display;

    Knob attack, hold, decay, sustain, curve, depth;
    Knob threshold, sensitivity, retrigger;
    Knob output;
    Knob midiNote, midiVelocity;
    int shownMode = -1;

    juce::Rectangle<int> envelopeSection, detectionSection, outputSection;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EnvelopeAudioProcessorEditor)
};
