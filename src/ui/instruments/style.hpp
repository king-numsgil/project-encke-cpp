#pragma once

#include <imgui.h>

// Every size and colour of the instruments, to be tuned here and nowhere
// else. The crosshair and the heading's markers are the shader's: lib/hud.
// Where each instrument lies in the image is render/instrument_atlas; which
// page each display shows is ui/instruments/pages.

namespace encke::instruments::style
{
    // -- colours, sRGB ---------------------------------------------------
    inline constexpr ImU32 kText       = IM_COL32(195, 249, 255, 255);
    inline constexpr ImU32 kDim        = IM_COL32(110, 150, 158, 255);
    inline constexpr ImU32 kWarning    = IM_COL32(255, 158, 63, 255);
    inline constexpr ImU32 kGood       = IM_COL32(108, 255, 124, 255);
    inline constexpr ImU32 kPrograde   = kGood;      // as lib/hud's markers
    inline constexpr ImU32 kRetrograde = kWarning;
    inline constexpr ImU32 kPageBack   = IM_COL32(4, 10, 12, 255);
    inline constexpr ImU32 kBoxBack    = IM_COL32(0, 0, 0, 170);

    // -- the dome, degrees of view ---------------------------------------
    inline constexpr f32 kDomeText = 1.3f;     // height
    inline constexpr f32 kDomeLine = 0.12f;    // width

    // The arrow toward a marker that is off the dome: how far in from the
    // rim, its length, and half its width.
    inline constexpr f64 kArrowMargin = 4.0;
    inline constexpr f32 kArrowLength = 1.8f;
    inline constexpr f32 kArrowHalf   = 0.8f;

    // A tape: how far it shows to either side of its middle, a short tick
    // every, a long one with its number every, and their lengths.
    inline constexpr f64 kTapeReach     = 15.0;
    inline constexpr f64 kTapeMinor     = 5.0;
    inline constexpr f64 kTapeMajor     = 10.0;
    inline constexpr f32 kTapeMinorTick = 0.5f;
    inline constexpr f32 kTapeMajorTick = 1.0f;

    // The heading's tape lies at this elevation; the elevation's stands this
    // far to the left, its middle at this elevation.
    inline constexpr f64 kHeadingTapeElevation   = 33.0;
    inline constexpr f64 kElevationTapeLeft      = 24.0;
    inline constexpr f64 kElevationTapeElevation = 9.0;

    // -- the displays, texels --------------------------------------------
    inline constexpr f32 kPageMargin = 28.0f;
    inline constexpr f32 kPageTitle  = 40.0f;   // text height
    inline constexpr f32 kPageText   = 38.0f;
    inline constexpr f32 kPageUnit   = 26.0f;
    inline constexpr f32 kPageRow    = 49.0f;
}
