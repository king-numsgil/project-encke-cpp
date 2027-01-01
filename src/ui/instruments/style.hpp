#pragma once

#include "ui/paint/painter.hpp"

// Every size and colour of the dome's overlay, to be tuned here and nowhere
// else. The crosshair and the heading's markers are the shader's: lib/hud.
// The displays' pages are the game mod's, mods/base/Pages, and have a style of
// their own there.

namespace encke::instruments::style
{
    // -- colours, sRGB ---------------------------------------------------
    inline constexpr u32 kText       = paint::rgba(195, 249, 255);
    inline constexpr u32 kDim        = paint::rgba(110, 150, 158);
    inline constexpr u32 kWarning    = paint::rgba(255, 158, 63);
    inline constexpr u32 kGood       = paint::rgba(108, 255, 124);
    inline constexpr u32 kPrograde   = kGood;      // as lib/hud's markers
    inline constexpr u32 kRetrograde = kWarning;
    inline constexpr u32 kBoxBack    = paint::rgba(0, 0, 0, 170);

    // How often a changing number is written anew.
    inline constexpr f64 kNumberSeconds = 0.1;

    // -- the dome, degrees of view ---------------------------------------
    inline constexpr f32 kDomeText = 1.3f;     // height
    inline constexpr f32 kDomeLine = 0.12f;    // width

    // The arrow toward a marker that is off the dome: how far in from the
    // rim, how near to dead astern the marker is when there is none, its
    // length, and half its width.
    inline constexpr f64 kArrowMargin = 4.0;
    inline constexpr f64 kArrowAstern = 5.0;
    inline constexpr f32 kArrowLength = 1.8f;
    inline constexpr f32 kArrowHalf   = 0.8f;

    // A tape: how far it shows to either side of its middle, a short tick
    // every, a long one with its number every, and their lengths.
    inline constexpr f64 kTapeReach     = 15.0;
    inline constexpr f64 kTapeMinor     = 5.0;
    inline constexpr f64 kTapeMajor     = 10.0;
    inline constexpr f32 kTapeMinorTick = 0.5f;
    inline constexpr f32 kTapeMajorTick = 1.0f;

    // The heading's tape lies at this elevation. The elevation's stands this
    // far to the right and the throttle and speed as far to the left, their
    // middles at this elevation.
    inline constexpr f64 kHeadingTapeElevation = 33.0;
    inline constexpr f64 kSideAzimuth          = 24.0;
    inline constexpr f64 kSideElevation        = 9.0;

    // The throttle's bar: from its middle to either end, and half its width.
    inline constexpr f32 kThrottleReach = 8.0f;
    inline constexpr f32 kThrottleHalf  = 0.5f;

    // From this speed, m/s, it reads in km/s.
    inline constexpr f64 kSpeedInKilometres = 10'000.0;
}
