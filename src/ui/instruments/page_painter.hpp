#pragma once

#include "mods/wire.generated.hpp"
#include "render/instrument_atlas.hpp"

#include <span>

namespace encke::paint
{
    class Painter;
}

namespace encke::instruments
{
    // A display is this many units high to the pages, whatever its region's
    // resolution.
    inline constexpr f32 kDisplayUnits = 512.0f;

    // Texels to a unit of a display drawn in `region`.
    f32 display_scale(Region const& region);

    // A page's commands, which are null for an empty one.
    span<mods::wire::DrawCommand const> commands_of(mods::wire::DisplayFrame const& display);

    // Draws what a page drew, .NET's list of commands, into `region`, over the
    // colour the page was cleared to. Nothing of it shows outside. A command
    // with a number that is not finite is left out. `images` is where the GPU
    // has each picture that DrawCommand::image counts, a bindless handle;
    // kInvalid, or one that is not in there, draws nothing.
    void paint_page(paint::Painter& painter, Region const& region, mods::wire::DisplayFrame const& display,
                    span<u32 const> images);
}
