#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace ParamIDs
{
    inline constexpr auto mode        = "mode";
    inline constexpr auto division    = "division";
    inline constexpr auto attack      = "attack";
    inline constexpr auto hold        = "hold";
    inline constexpr auto decay       = "decay";
    inline constexpr auto sustain     = "sustain";
    inline constexpr auto curve       = "curve";
    inline constexpr auto depth       = "depth";
    inline constexpr auto threshold   = "threshold";
    inline constexpr auto sensitivity = "sensitivity";
    inline constexpr auto retrigger   = "retrigger";
    inline constexpr auto output      = "output";
    inline constexpr auto midiNote    = "midiNote";
    inline constexpr auto midiVelocity = "midiVelocity";
}

enum class TriggerMode { TempoSync = 0, Transient = 1, Midi = 2 };

struct Division
{
    const char* name;
    double quarters;   // length in quarter notes; <= 0 means "bars" (multiplied by bar length)
    double bars;
};

inline const std::array<Division, 11> divisions {{
    { "1/32",   0.125,       0.0 },
    { "1/16T",  1.0 / 6.0,   0.0 },
    { "1/16",   0.25,        0.0 },
    { "1/8T",   1.0 / 3.0,   0.0 },
    { "1/8",    0.5,         0.0 },
    { "1/4T",   2.0 / 3.0,   0.0 },
    { "1/4",    1.0,         0.0 },
    { "1/2",    2.0,         0.0 },
    { "1 Bar",  0.0,         1.0 },
    { "2 Bars", 0.0,         2.0 },
    { "4 Bars", 0.0,         4.0 },
}};

inline constexpr int defaultDivisionIndex = 6; // 1/4
