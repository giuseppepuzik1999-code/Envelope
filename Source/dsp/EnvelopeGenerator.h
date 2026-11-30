#pragma once

#include <algorithm>
#include <cmath>

namespace env
{

/**
    Retriggerable AHDS envelope (Attack, Hold, Decay, Sustain).

    There is no note-off in an audio effect, so the envelope simply sits on
    the sustain level until the next trigger. Every trigger restarts the
    attack from zero (that is what makes "pumping" possible); the processor
    smooths the resulting gain over ~1 ms so the jump does not click.
*/
class EnvelopeGenerator
{
public:
    struct Settings
    {
        float attackMs  = 5.0f;
        float holdMs    = 20.0f;
        float decayMs   = 200.0f;
        float sustain   = 0.2f;   // 0..1
        float curve     = 0.5f;   // -1 (log) .. 0 (linear) .. +1 (exp)
    };

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        reset();
    }

    void reset() noexcept
    {
        stage = Stage::Idle;
        level = 0.0f;
        stageTime = 0.0;
    }

    void setSettings (const Settings& s) noexcept { settings = s; }

    void trigger() noexcept
    {
        stage = Stage::Attack;
        stageTime = 0.0;
    }

    /** Advances by one sample and returns the envelope value (0..1). */
    float next() noexcept
    {
        const double dt = 1000.0 / sampleRate; // ms per sample

        switch (stage)
        {
            case Stage::Idle:
                // Before the very first trigger we stay fully open so the
                // signal is not muted while waiting for a note / the grid.
                level = 1.0f;
                break;

            case Stage::Attack:
            {
                const double len = std::max (0.01, (double) settings.attackMs);
                const float t = (float) std::min (1.0, stageTime / len);
                level = t;
                advance (dt, len, Stage::Hold);
                break;
            }

            case Stage::Hold:
                level = 1.0f;
                advance (dt, (double) settings.holdMs, Stage::Decay);
                break;

            case Stage::Decay:
            {
                const double len = std::max (0.01, (double) settings.decayMs);
                const float t = (float) std::min (1.0, stageTime / len);
                level = settings.sustain + (1.0f - settings.sustain) * shape (1.0f - t);
                advance (dt, len, Stage::Sustain);
                break;
            }

            case Stage::Sustain:
                level = settings.sustain;
                break;
        }

        return level;
    }

    float getLevel() const noexcept { return level; }

    /** Static evaluation of the shape at a given time after a trigger (used by the UI). */
    static float evaluate (const Settings& s, float ms) noexcept
    {
        if (ms < s.attackMs)
            return s.attackMs > 0.0f ? ms / s.attackMs : 1.0f;
        ms -= s.attackMs;
        if (ms < s.holdMs)
            return 1.0f;
        ms -= s.holdMs;
        if (ms < s.decayMs)
            return s.sustain + (1.0f - s.sustain) * shapeWith (s.curve, 1.0f - ms / s.decayMs);
        return s.sustain;
    }

private:
    enum class Stage { Idle, Attack, Hold, Decay, Sustain };

    void advance (double dt, double len, Stage nextStage) noexcept
    {
        stageTime += dt;
        if (stageTime >= len)
        {
            stageTime -= len;
            stage = nextStage;
        }
    }

    float shape (float x) const noexcept { return shapeWith (settings.curve, x); }

    /** x in 0..1 (1 = start of decay). curve > 0 bends towards a fast,
        exponential-like drop, curve < 0 towards a slow, rounded drop. */
    static float shapeWith (float curve, float x) noexcept
    {
        x = std::clamp (x, 0.0f, 1.0f);
        const float k = std::pow (4.0f, curve); // 0.25 .. 4
        return std::pow (x, k);
    }

    Settings settings;
    double sampleRate = 44100.0;
    Stage stage = Stage::Idle;
    float level = 1.0f;
    double stageTime = 0.0;
};

} // namespace env
