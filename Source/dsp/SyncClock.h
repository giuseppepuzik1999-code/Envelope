#pragma once

#include <cmath>

namespace env
{

/**
    Turns a musical position (in quarter notes) into grid triggers.

    When the host transport runs we follow the host's PPQ position exactly,
    so the envelope stays locked even after jumps and loops. When the
    transport is stopped the clock free-runs at the host tempo, so the effect
    can still be auditioned.
*/
class SyncClock
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        reset();
    }

    void reset() noexcept
    {
        lastStep = -1;
        ppq = 0.0;
    }

    /** Call at the start of each block. */
    void beginBlock (bool hostPlaying, double hostPpq, double newBpm) noexcept
    {
        bpm = newBpm > 1.0 ? newBpm : 120.0;

        if (hostPlaying)
        {
            // Large jump (loop / relocate) -> force a trigger on the next grid evaluation.
            if (! wasPlaying || std::abs (hostPpq - ppq) > 0.05)
                lastStep = -1;
            ppq = hostPpq;
        }
        wasPlaying = hostPlaying;
    }

    /** Advances one sample. Returns true when a new grid step begins. */
    bool next (double stepInQuarters) noexcept
    {
        const auto step = (long long) std::floor (ppq / stepInQuarters + 1.0e-9);
        const bool fire = step != lastStep;
        lastStep = step;
        ppq += bpm / (60.0 * sampleRate);
        return fire;
    }

    double getPpq() const noexcept { return ppq; }
    double getBpm() const noexcept { return bpm; }

private:
    double sampleRate = 44100.0;
    double bpm = 120.0;
    double ppq = 0.0;
    long long lastStep = -1;
    bool wasPlaying = false;
};

} // namespace env
