#pragma once

#include <algorithm>
#include <cmath>

namespace env
{

/**
    Simple onset / attack detector.

    Two envelope followers run on the (mono) input: a fast one that reacts to
    the attack of a note and a slow one that tracks the overall level. An
    onset is reported when the fast follower rises above the slow one by more
    than `sensitivityDb`, the signal is louder than `thresholdDb`, and at least
    `minIntervalMs` have passed since the last onset.
*/
class TransientDetector
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        fastAtt = coeff (0.3);
        fastRel = coeff (15.0);
        slowAtt = coeff (25.0);
        slowRel = coeff (250.0);
        reset();
    }

    void reset() noexcept
    {
        fast = slow = 0.0f;
        samplesSinceOnset = 1 << 30;
        armed = true;
    }

    void setThresholdDb (float db) noexcept   { threshold = dbToGain (db); }
    void setSensitivityDb (float db) noexcept { ratio = dbToGain (db); }
    void setMinIntervalMs (float ms) noexcept { minIntervalSamples = (int) (ms * 0.001 * sampleRate); }

    /** Feed one mono sample; returns true if an onset was detected at this sample. */
    bool process (float x) noexcept
    {
        const float a = std::abs (x);

        fast += (a > fast ? fastAtt : fastRel) * (a - fast);
        slow += (a > slow ? slowAtt : slowRel) * (a - slow);

        if (samplesSinceOnset < (1 << 30))
            ++samplesSinceOnset;

        const float floor = 1.0e-6f;
        const bool above = fast > threshold && fast > (slow + floor) * ratio;

        // Hysteresis: re-arm only once the fast follower fell back close to the slow one.
        if (! armed && fast < (slow + floor) * (1.0f + 0.5f * (ratio - 1.0f)))
            armed = true;

        if (above && armed && samplesSinceOnset >= minIntervalSamples)
        {
            armed = false;
            samplesSinceOnset = 0;
            return true;
        }

        return false;
    }

    float getFastLevel() const noexcept { return fast; }

private:
    float coeff (double ms) const noexcept
    {
        return (float) (1.0 - std::exp (-1.0 / (ms * 0.001 * sampleRate)));
    }

    static float dbToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }

    double sampleRate = 44100.0;
    float fastAtt = 0, fastRel = 0, slowAtt = 0, slowRel = 0;
    float fast = 0, slow = 0;
    float threshold = 0.01f;
    float ratio = 2.0f;
    int minIntervalSamples = 2205;
    int samplesSinceOnset = 1 << 30;
    bool armed = true;
};

} // namespace env
