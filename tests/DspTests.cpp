// Plain C++ tests for the DSP building blocks (no JUCE needed).
// Build & run:  cmake -B build -DENVELOPE_BUILD_TESTS=ON && cmake --build build --target EnvelopeDspTests && ./build/EnvelopeDspTests
#include "../Source/dsp/EnvelopeGenerator.h"
#include "../Source/dsp/SyncClock.h"
#include "../Source/dsp/TransientDetector.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void testEnvelopeShape()
{
    env::EnvelopeGenerator e;
    e.prepare (48000.0);
    env::EnvelopeGenerator::Settings s;
    s.attackMs = 10.0f; s.holdMs = 10.0f; s.decayMs = 100.0f; s.sustain = 0.25f; s.curve = 0.0f;
    e.setSettings (s);

    // run until sustain so the attack starts from the sustain level
    e.trigger();
    for (int i = 0; i < 48000; ++i) e.next();
    CHECK (std::abs (e.getLevel() - 0.25f) < 1e-4f);

    e.trigger();
    float v = 0;
    for (int i = 0; i < 480; ++i) v = e.next();        // end of attack (10 ms)
    CHECK (v > 0.98f);
    for (int i = 0; i < 480; ++i) v = e.next();        // hold
    CHECK (std::abs (v - 1.0f) < 1e-4f);
    for (int i = 0; i < 2400; ++i) v = e.next();       // half way into linear decay
    CHECK (std::abs (v - (0.25f + 0.75f * 0.5f)) < 0.01f);
    for (int i = 0; i < 4800; ++i) v = e.next();
    CHECK (std::abs (v - 0.25f) < 1e-4f);

    CHECK (std::abs (env::EnvelopeGenerator::evaluate (s, 70.0f) - (0.25f + 0.75f * 0.5f)) < 1e-4f);
}

static void testSyncClock()
{
    const double sr = 48000.0;
    env::SyncClock c;
    c.prepare (sr);

    // 120 BPM, 1/4 note steps -> one trigger every 0.5 s = 24000 samples
    std::vector<int> triggers;
    const int block = 512;
    double hostPpq = 0.0;
    for (int b = 0; b < 200; ++b)
    {
        c.beginBlock (true, hostPpq, 120.0);
        for (int i = 0; i < block; ++i)
            if (c.next (1.0))
                triggers.push_back (b * block + i);
        hostPpq += block * 2.0 / sr;
    }
    CHECK (triggers.size() >= 4);
    for (size_t i = 1; i < triggers.size(); ++i)
        CHECK (std::abs ((triggers[i] - triggers[i - 1]) - 24000) <= 1);

    // a loop jump back to 0 must retrigger
    c.beginBlock (true, 0.5, 120.0);
    bool fired = false;
    for (int i = 0; i < 16; ++i) fired |= c.next (1.0);
    CHECK (fired);
}

static void testTransientDetector()
{
    const double sr = 48000.0;
    env::TransientDetector d;
    d.prepare (sr);
    d.setThresholdDb (-40.0f);
    d.setSensitivityDb (6.0f);
    d.setMinIntervalMs (50.0f);

    // Plucks: 4 notes, 300 ms apart, decaying sine + a bit of noise floor.
    std::mt19937 rng (1);
    std::normal_distribution<float> noise (0.0f, 0.001f);
    const int n = (int) (sr * 1.4);
    std::vector<int> onsets;
    const int noteStarts[] = { 4800, 4800 + 14400, 4800 + 28800, 4800 + 43200 };
    for (int i = 0; i < n; ++i)
    {
        float x = noise (rng);
        for (int start : noteStarts)
            if (i >= start)
            {
                const float t = (float) (i - start) / (float) sr;
                x += 0.5f * std::exp (-t * 12.0f) * std::sin (2.0f * 3.14159265f * 220.0f * t);
            }
        if (d.process (x))
            onsets.push_back (i);
    }

    std::printf ("detected onsets:");
    for (int o : onsets) std::printf (" %d", o);
    std::printf ("\n");

    CHECK (onsets.size() == 4);
    for (size_t i = 0; i < onsets.size() && i < 4; ++i)
        CHECK (onsets[i] >= noteStarts[i] && onsets[i] - noteStarts[i] < 480); // < 10 ms latency
}

int main()
{
    testEnvelopeShape();
    testSyncClock();
    testTransientDetector();
    if (failures == 0) std::printf ("All DSP tests passed.\n");
    return failures == 0 ? 0 : 1;
}
