#include "core/pch.hpp"

#include "ui/instruments/dome_math.hpp"

#include <algorithm>
#include <cmath>

namespace encke::instruments
{
    namespace
    {
        constexpr f64 kPi = 3.14159265358979323846;

        // Within the dome less `margin` on every side.
        bool shown(f64vec2 const& at, ViewScreen const& dome, f64 margin)
        {
            return std::abs(at.x) <= dome.azimuth - margin && at.y >= dome.elevation_low + margin &&
                   at.y <= dome.elevation_high - margin;
        }
    }

    StarAngles star_angles(f64vec3 const& world)
    {
        f64 const elevation = std::asin(std::clamp(world.y, -1.0, 1.0));
        if (std::hypot(world.x, world.z) < 1e-9)
        {
            return StarAngles{.heading = 0.0, .elevation = elevation};
        }
        f64 const heading = std::atan2(world.z, world.x);
        return StarAngles{.heading = heading < 0.0 ? heading + 2.0 * kPi : heading, .elevation = elevation};
    }

    f64vec2 on_dome(f64vec3 const& direction)
    {
        return f64vec2{std::atan2(-direction.x, direction.z), std::asin(std::clamp(direction.y, -1.0, 1.0))};
    }

    optional<EdgeArrow> edge_arrow(f64vec3 const& marker, ViewScreen const& dome, f64 margin, f64 astern)
    {
        f64 const angle = std::acos(std::clamp(marker.z, -1.0, 1.0));
        if (shown(on_dome(marker), dome, 0.0) || angle > kPi - astern)
        {
            return nullopt;
        }

        // Along the great circle from the bow through the marker.
        f64vec2 const sideways{marker.x, marker.y};
        f64 const     length = glm::length(sideways);
        f64vec2 const way    = length > 1e-9 ? sideways / length : f64vec2{0.0, 1.0};
        auto const    along  = [&way](f64 turned) {
            return on_dome(f64vec3{way * std::sin(turned), std::cos(turned)});
        };

        // Out in steps to the first beyond the margin, then halved down to it.
        constexpr f64 kStep = kPi / 360.0;
        f64           out   = kStep;
        while (out < kPi && shown(along(out), dome, margin))
        {
            out += kStep;
        }
        f64 in = out - kStep;
        for (u32 halving = 0; halving < 24; ++halving)
        {
            f64 const middle = 0.5 * (in + out);
            (shown(along(middle), dome, margin) ? in : out) = middle;
        }

        f64vec2 const at     = along(in);
        f64vec2 const change = along(in + 1e-4) - at;
        // A degree of azimuth is narrower the further up.
        return EdgeArrow{
            .at     = at,
            .toward = glm::normalize(f64vec2{change.x * std::cos(at.y), change.y}),
            .angle  = angle,
        };
    }
}
