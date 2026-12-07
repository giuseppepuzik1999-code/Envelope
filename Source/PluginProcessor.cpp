#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::NormalisableRange<float> msRange (float min, float max, float centre)
    {
        juce::NormalisableRange<float> r (min, max);
        r.setSkewForCentre (centre);
        return r;
    }

    juce::String msToText (float v, int)
    {
        // note: juce::String (v, 0) would print all decimals, so round explicitly
        return v < 1000.0f ? (v < 10.0f ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + " ms"
                           : juce::String (v / 1000.0f, 2) + " s";
    }

    juce::AudioParameterFloatAttributes msAttributes()
    {
        return juce::AudioParameterFloatAttributes().withStringFromValueFunction (msToText);
    }

    juce::AudioParameterFloatAttributes percentAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })
            .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue() / 100.0f; });
    }

    juce::AudioParameterFloatAttributes dbAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; });
    }
}

EnvelopeAudioProcessor::EnvelopeAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "EnvelopeState", createParameterLayout())
{
    modeParam        = apvts.getRawParameterValue (ParamIDs::mode);
    divisionParam    = apvts.getRawParameterValue (ParamIDs::division);
    attackParam      = apvts.getRawParameterValue (ParamIDs::attack);
    holdParam        = apvts.getRawParameterValue (ParamIDs::hold);
    decayParam       = apvts.getRawParameterValue (ParamIDs::decay);
    sustainParam     = apvts.getRawParameterValue (ParamIDs::sustain);
    curveParam       = apvts.getRawParameterValue (ParamIDs::curve);
    depthParam       = apvts.getRawParameterValue (ParamIDs::depth);
    thresholdParam   = apvts.getRawParameterValue (ParamIDs::threshold);
    sensitivityParam = apvts.getRawParameterValue (ParamIDs::sensitivity);
    retriggerParam   = apvts.getRawParameterValue (ParamIDs::retrigger);
    outputParam      = apvts.getRawParameterValue (ParamIDs::output);
    midiNoteParam    = apvts.getRawParameterValue (ParamIDs::midiNote);
    midiVelParam     = apvts.getRawParameterValue (ParamIDs::midiVelocity);
}

juce::AudioProcessorValueTreeState::ParameterLayout EnvelopeAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    StringArray divisionNames;
    for (auto& d : divisions)
        divisionNames.add (d.name);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::mode, 1 }, "Trigger Mode",
                                                        StringArray { "Tempo Sync", "Transient", "MIDI" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::division, 1 }, "Division",
                                                        divisionNames, defaultDivisionIndex));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::attack, 1 }, "Attack",
                                                       msRange (0.1f, 1000.0f, 30.0f), 5.0f, msAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::hold, 1 }, "Hold",
                                                       msRange (0.0f, 2000.0f, 100.0f), 20.0f, msAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::decay, 1 }, "Decay",
                                                       msRange (1.0f, 5000.0f, 300.0f), 250.0f, msAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::sustain, 1 }, "Sustain",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.2f, percentAttributes()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::curve, 1 }, "Curve",
                                                       NormalisableRange<float> (-1.0f, 1.0f), 0.4f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (
                                                           [] (float v, int) { return String (v, 2); })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::depth, 1 }, "Depth",
                                                       NormalisableRange<float> (0.0f, 1.0f), 1.0f, percentAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::threshold, 1 }, "Threshold",
                                                       NormalisableRange<float> (-70.0f, 0.0f, 0.1f), -40.0f, dbAttributes()));
    {
        NormalisableRange<float> sensRange (0.5f, 24.0f, 0.1f);
        sensRange.setSkewForCentre (6.0f);   // more resolution in the useful 1-10 dB area
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::sensitivity, 1 }, "Sensitivity",
                                                           sensRange, 6.0f, dbAttributes()));
    }
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::retrigger, 1 }, "Retrigger Time",
                                                       msRange (1.0f, 1000.0f, 60.0f), 60.0f, msAttributes()));

    layout.add (std::make_unique<AudioParameterInt> (ParameterID { ParamIDs::midiNote, 1 }, "MIDI Note", -1, 127, -1,
                                                     AudioParameterIntAttributes()
                                                         .withStringFromValueFunction ([] (int v, int)
                                                         {
                                                             // Octave numbering like FL Studio: note 60 = C5
                                                             return v < 0 ? String ("Any")
                                                                          : MidiMessage::getMidiNoteName (v, true, true, 5) + " (" + String (v) + ")";
                                                         })
                                                         .withValueFromStringFunction ([] (const String& s)
                                                         {
                                                             const auto t = s.upToFirstOccurrenceOf ("(", false, false).trim();
                                                             if (t.isEmpty() || t.equalsIgnoreCase ("any")) return -1;
                                                             if (t.containsOnly ("0123456789")) return jlimit (0, 127, t.getIntValue());
                                                             for (int n = 0; n < 128; ++n)
                                                                 if (MidiMessage::getMidiNoteName (n, true, true, 5).equalsIgnoreCase (t)
                                                                     || MidiMessage::getMidiNoteName (n, false, true, 5).equalsIgnoreCase (t))
                                                                     return n;
                                                             return -1;
                                                         })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::midiVelocity, 1 }, "MIDI Velocity",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.0f, percentAttributes()));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::output, 1 }, "Output",
                                                       NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, dbAttributes()));
    return layout;
}

bool EnvelopeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void EnvelopeAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    envelope.prepare (sampleRate);
    detector.prepare (sampleRate);
    clock.prepare (sampleRate);
    samplesSinceTrigger = 0.0;
    outputGain.reset (sampleRate, 0.02);
    declickCoeff = (float) (1.0 - std::exp (-1.0 / (0.0007 * sampleRate))); // ~0.7 ms
    smoothedGain = 1.0f;
    velocityScale = 1.0f;
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
}

env::EnvelopeGenerator::Settings EnvelopeAudioProcessor::getEnvelopeSettings() const
{
    env::EnvelopeGenerator::Settings s;
    s.attackMs = attackParam->load();
    s.holdMs   = holdParam->load();
    s.decayMs  = decayParam->load();
    s.sustain  = sustainParam->load();
    s.curve    = curveParam->load();
    return s;
}

double EnvelopeAudioProcessor::getStepInQuarters() const
{
    const auto index = juce::jlimit (0, (int) divisions.size() - 1, (int) divisionParam->load());
    const auto& d = divisions[(size_t) index];
    if (d.bars > 0.0)
        return d.bars * timeSigNumerator * 4.0 / timeSigDenominator;
    return d.quarters;
}

double EnvelopeAudioProcessor::getStepLengthMs() const
{
    return getStepInQuarters() * 60000.0 / juce::jmax (1.0f, uiBpm.load());
}

void EnvelopeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = getTotalNumOutputChannels();

    for (int ch = getTotalNumInputChannels(); ch < numChannels; ++ch)
        buffer.clear (ch, 0, numSamples);

    // ---- host transport ----
    bool playing = false;
    double ppq = 0.0, bpm = 120.0;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) ppq = *p;
            if (auto ts = pos->getTimeSignature())
            {
                timeSigNumerator   = juce::jmax (1, ts->numerator);
                timeSigDenominator = juce::jmax (1, ts->denominator);
            }
            playing = pos->getIsPlaying() && pos->getPpqPosition().hasValue();
        }
    }
    clock.beginBlock (playing, ppq, bpm);
    uiBpm.store ((float) bpm);
    uiHostPlaying.store (playing);

    // ---- parameters ----
    const auto mode = (TriggerMode) juce::roundToInt (modeParam->load());
    envelope.setSettings (getEnvelopeSettings());
    detector.setThresholdDb (thresholdParam->load());
    detector.setSensitivityDb (sensitivityParam->load());
    detector.setMinIntervalMs (retriggerParam->load());
    const int midiNote = juce::roundToInt (midiNoteParam->load());
    const float velAmount = midiVelParam->load();
    const float depth = depthParam->load();
    const double stepQuarters = getStepInQuarters();
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

    auto* const* channels = buffer.getArrayOfWritePointers();
    int triggers = 0;
    float gainNow = 1.0f;

    // MIDI note-ons are handled sample-accurately; other modes ignore MIDI.
    auto midiIt = midi.cbegin();
    const auto midiEnd = midi.cend();

    for (int i = 0; i < numSamples; ++i)
    {
        // The detector always runs so its meter is live, but it only triggers in Transient mode.
        float peak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            peak = juce::jmax (peak, std::abs (channels[ch][i]));
        const bool onset = detector.process (peak);
        const bool gridStep = clock.next (stepQuarters);

        bool noteOn = false;
        for (; midiIt != midiEnd && (*midiIt).samplePosition <= i; ++midiIt)
        {
            const auto msg = (*midiIt).getMessage();
            if (msg.isNoteOn() && (midiNote < 0 || msg.getNoteNumber() == midiNote))
            {
                noteOn = true;
                velocityScale = 1.0f - velAmount * (1.0f - msg.getFloatVelocity());
            }
        }

        if ((mode == TriggerMode::Transient && onset)
            || (mode == TriggerMode::TempoSync && gridStep)
            || (mode == TriggerMode::Midi && noteOn))
        {
            envelope.trigger();
            samplesSinceTrigger = 0.0;
            ++triggers;
        }

        const float e = envelope.next();
        const float d = mode == TriggerMode::Midi ? depth * velocityScale : depth;
        gainNow = 1.0f - d * (1.0f - e);
        smoothedGain += declickCoeff * (gainNow - smoothedGain);
        const float g = smoothedGain * outputGain.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] *= g;

        samplesSinceTrigger += 1.0;
    }

    uiEnvelopeLevel.store (gainNow);
    uiMsSinceTrigger.store ((float) (samplesSinceTrigger * 1000.0 / currentSampleRate));
    uiInputLevel.store (detector.getLevel());
    if (triggers > 0)
        uiTriggerCount.fetch_add (triggers);
}

void EnvelopeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void EnvelopeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* EnvelopeAudioProcessor::createEditor()
{
    return new EnvelopeAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new EnvelopeAudioProcessor();
}
