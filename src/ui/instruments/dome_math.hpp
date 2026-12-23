#pragma once

#include "render/components.hpp"

// The geometry of what the dome's overlay shows; no drawing. Directions are
// unit, in the sensor's frame, +Z ahead, +Y up, +X the viewer's left, unless
// they say world. Places on the dome are angles, x azimuth to the viewer's
// RIGHT and y elevation. Radians.

namespace encke::instruments
{
    // Which way a direction in the world points, against axes fixed among
    // the stars: `heading` from 0 to 2 pi, from the world's +X, growing as
    // one turns right with north (+Y) up; `elevation` toward north. Heading
    // means nothing straight north or south, and is 0 there.
    struct StarAngles
    {
        f64 heading   = 0.0;
        f64 elevation = 0.0;

        bool operator==(StarAngles const&) const = default;
    };
    StarAngles star_angles(f64vec3 const& world);

    // Where on the dome a direction is shown.
    f64vec2 on_dome(f64vec3 const& direction);

    // Where to point at what the dome does not show.
    struct EdgeArrow
    {
        f64vec2 at{0.0};       // on the dome
        f64vec2 toward{0.0};   // unit, as the eye sees it: right, up
        f64     angle = 0.0;   // from the bow to the marker
    };

    // The arrow to `marker`, `margin` in from the dome's rim, where the
    // shortest turn that brings the bow onto it leaves the dome. Nullopt
    // while the dome shows the marker, and while it is within `astern` of dead
    // astern: every turn there is about as short, so that the least noise
    // would send the arrow round the rim.
    optional<EdgeArrow> edge_arrow(f64vec3 const& marker, ViewScreen const& dome, f64 margin, f64 astern);
}
