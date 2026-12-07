#pragma once

#include <algorithm>
#include <cmath>

namespace env
{

/**
    Onset / attack detector.

    The detector looks at the peak of all input channels (no mono sum, so
    out-of-phase stereo content cannot cancel itself out) and reports an
    onset in two situations:

    1. Threshold crossing: the level rises above `thresholdDb` coming from
       below. This always fires, so "level goes over the threshold" reliably
       means "trigger". The detector re-arms once the level has fallen
       `hysteresisDb` below the threshold, so a signal hovering right at the
       threshold does not chatter.

    2. Level jump: while the signal is already above the threshold (e.g. a new
       note on top of a ringing one), an onset is reported when the level
       jumps more than `sensitivityDb` above its recent average. It re-arms
       once the jump has settled back to half of that.

    Both are limited by `minIntervalMs` (retrigger time).

    The level follower has an instant attack and a short peak hold, so a
    transient is seen on the very first sample that crosses, and low notes
    (whose waveform passes through zero) do not make the level ripple.
*/
class TransientDetector
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        holdSamples = (int) (0.012 * sampleRate);   // covers half a period down to ~40 Hz
        levelRel = coeff (25.0);
        avgAtt   = coeff (15.0);
        avgRel   = coeff (40.0);
        reset();
    }

    void reset() noexcept
    {
        level = avg = 0.0f;
        holdCounter = 0;
        samplesSinceOnset = never;
        gateOpen = false;
        jumpArmed = true;
    }

    void setThresholdDb (float db) noexcept   { thresholdDb = db; updateThresholds(); }
    void setHysteresisDb (float db) noexcept  { hysteresisDb = std::max (0.0f, db); updateThresholds(); }
    void setSensitivityDb (float db) noexcept
    {
        jumpRatio  = dbToGain (std::max (0.1f, db));
        rearmRatio = dbToGain (std::max (0.1f, db) * 0.5f);
    }
    void setMinIntervalMs (float ms) noexcept { minIntervalSamples = (int) (ms * 0.001 * sampleRate); }

    /** Feed the peak (max |x|) of all channels at one sample; returns true on an onset. */
    bool process (float peak) noexcept
    {
        const float a = std::abs (peak);

        // level: instant attack, short hold, then release
        if (a >= level)
        {
            level = a;
            holdCounter = holdSamples;
        }
        else if (holdCounter > 0)
        {
            --holdCounter;
        }
        else
        {
            level += levelRel * (a - level);
        }

        // running average of the level (what a "jump" is measured against)
        avg += (level > avg ? avgAtt : avgRel) * (level - avg);

        if (samplesSinceOnset < never)
            ++samplesSinceOnset;

        bool onset = false;
        const bool intervalOk = samplesSinceOnset >= minIntervalSamples;
        const float floor = 1.0e-7f;

        // 1) threshold crossing with hysteresis
        if (! gateOpen)
        {
            if (level > threshold)
            {
                gateOpen = true;
                onset = true;
            }
        }
        else if (level < rearmThreshold)
        {
            gateOpen = false;
        }

        // 2) level jump while above the threshold
        if (! jumpArmed && level < (avg + floor) * rearmRatio)
            jumpArmed = true;

        if (jumpArmed && level > threshold && level > (avg + floor) * jumpRatio)
        {
            jumpArmed = false;
            onset = true;
        }

        if (onset && intervalOk)
        {
            samplesSinceOnset = 0;
            jumpArmed = false;   // the average still has to catch up with this hit
            return true;
        }

        return false;
    }

    /** Current detector level (linear), as compared against the threshold. */
    float getLevel() const noexcept { return level; }

private:
    static constexpr int never = 1 << 30;

    float coeff (double ms) const noexcept
    {
        return (float) (1.0 - std::exp (-1.0 / (ms * 0.001 * sampleRate)));
    }

    static float dbToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }

    void updateThresholds() noexcept
    {
        threshold = dbToGain (thresholdDb);
        rearmThreshold = dbToGain (thresholdDb - hysteresisDb);
    }

    double sampleRate = 44100.0;
    int holdSamples = 0, holdCounter = 0;
    float levelRel = 0, avgAtt = 0, avgRel = 0;
    float level = 0, avg = 0;

    float thresholdDb = -40.0f, hysteresisDb = 3.0f;
    float threshold = 0.01f, rearmThreshold = 0.007f;
    float jumpRatio = 2.0f, rearmRatio = 1.41f;
    int minIntervalSamples = 2205;
    int samplesSinceOnset = never;
    bool gateOpen = false, jumpArmed = true;
};

} // namespace env
