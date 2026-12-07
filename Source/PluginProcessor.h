#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

#include "Parameters.h"
#include "dsp/EnvelopeGenerator.h"
#include "dsp/SyncClock.h"
#include "dsp/TransientDetector.h"

class EnvelopeAudioProcessor : public juce::AudioProcessor
{
public:
    EnvelopeAudioProcessor();
    ~EnvelopeAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;

    /** Current envelope settings as set by the parameters (for drawing). */
    env::EnvelopeGenerator::Settings getEnvelopeSettings() const;

    /** Length of one sync step in milliseconds at the current tempo. */
    double getStepLengthMs() const;

    /** Length of one sync step in quarter notes (bars use the host's time signature). */
    double getStepInQuarters() const;

    // ---- state shared with the editor (written on the audio thread) ----
    std::atomic<float> uiEnvelopeLevel   { 1.0f };   // current gain applied (0..1)
    std::atomic<float> uiMsSinceTrigger  { 0.0f };
    std::atomic<int>   uiTriggerCount    { 0 };
    std::atomic<float> uiInputLevel      { 0.0f };   // detector level (linear), compared to the threshold
    std::atomic<float> uiBpm             { 120.0f };
    std::atomic<bool>  uiHostPlaying     { false };

private:

    env::EnvelopeGenerator envelope;
    env::TransientDetector detector;
    env::SyncClock clock;

    double currentSampleRate = 44100.0;
    double samplesSinceTrigger = 0.0;
    double timeSigNumerator = 4.0, timeSigDenominator = 4.0;

    juce::SmoothedValue<float> outputGain;
    float declickCoeff = 0.0f, smoothedGain = 1.0f;
    float velocityScale = 1.0f;   // depth scaling from the last MIDI note's velocity

    std::atomic<float>* modeParam        = nullptr;
    std::atomic<float>* divisionParam    = nullptr;
    std::atomic<float>* attackParam      = nullptr;
    std::atomic<float>* holdParam        = nullptr;
    std::atomic<float>* decayParam       = nullptr;
    std::atomic<float>* sustainParam     = nullptr;
    std::atomic<float>* curveParam       = nullptr;
    std::atomic<float>* depthParam       = nullptr;
    std::atomic<float>* thresholdParam   = nullptr;
    std::atomic<float>* sensitivityParam = nullptr;
    std::atomic<float>* retriggerParam   = nullptr;
    std::atomic<float>* outputParam      = nullptr;
    std::atomic<float>* midiNoteParam    = nullptr;
    std::atomic<float>* midiVelParam     = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EnvelopeAudioProcessor)
};
