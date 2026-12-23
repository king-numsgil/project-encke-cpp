#pragma once

#include "mods/wire.generated.hpp"
#include "render/instrument_atlas.hpp"

#include <span>

struct ImDrawList;

namespace encke::instruments
{
    // A display is this many units high to the pages, whatever its region's
    // resolution.
    inline constexpr f32 kDisplayUnits = 512.0f;

    // Texels to a unit of a display drawn in `region`.
    f32 display_scale(Region const& region);

    // A page's commands, which are null for an empty one.
    span<mods::wire::DrawCommand const> commands_of(mods::wire::DisplayFrame const& display);

    // Draws what a page drew, .NET's list of commands, into `region`. With
    // the instruments' ImGui current, inside a window that clips to the
    // region. A command with a number that is not finite is left out.
    void paint_page(ImDrawList& list, Region const& region, mods::wire::DisplayFrame const& display);
}
