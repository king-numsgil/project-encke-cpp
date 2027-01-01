#pragma once

#include <limits>

// The tree that everything in space hangs in: the Sun, the planets about it,
// their moons about them, and a ship about whichever pulls on her. Each is kept
// as its place from the one above, so no number is larger than it has to be.
namespace encke
{
    // A place and a velocity from the centre of some body, in axes that do not
    // turn, metres and m/s.
    struct Motion
    {
        f64vec3 position{0.0};
        f64vec3 velocity{0.0};
    };

    // An ellipse about a body, and where on it something is when. Nothing
    // disturbs it, so it is worked out for any time and never stepped.
    struct KeplerOrbit
    {
        f64     half_axis    = 0.0;            // half the long way across, metres
        f64     eccentricity = 0.0;            // 0 to under 1
        f64vec3 lowest{1.0, 0.0, 0.0};         // toward its lowest point, unit
        f64vec3 onward{0.0, 0.0, -1.0};        // a quarter further round, unit
        f64     mean = 0.0;                    // the mean anomaly at a clock of 0, radians
        f64     rate = 0.0;                    // what it grows by, radians a second
    };

    Motion motion_at(KeplerOrbit const& orbit, f64 clock);

    // On the entity of a star, a planet or a moon that ships can go about. The
    // body it goes round itself is its Transform's parent, and it has no rotation:
    // what hangs from it is in the world's axes.
    struct Primary
    {
        // Among the game's stars and bodies, in the order they were added.
        i32 index = 0;

        f64 radius          = 0.0;
        f64 surface_gravity = 0.0;   // m/s^2 at the radius

        // How far its sphere of influence reaches from its centre: in there it
        // alone pulls, and past it only the body above. Infinite at the top.
        f64 reach = std::numeric_limits<f64>::infinity();

        // None for one that stands still, where its Transform has it.
        optional<KeplerOrbit> orbit = {};
    };

    // The body that an entity is placed from: its Transform's parent, if that is
    // a Primary, and else null.
    entt::entity primary_of(entt::registry const& registry, entt::entity entity);

    // The centre of `from` as seen from that of `to`, at a time. Null is the frame
    // that the top of the tree stands in. Through the nearest body above both, so
    // that the Sun's distance does not come into it between the Earth and the Moon.
    Motion between(entt::registry const& registry, entt::entity from, entt::entity to, f64 clock);

    // Which body's sphere of influence something is in that was in that of
    // `around`, `place` from its centre: the one above once it is past the reach,
    // one below if inside its, or else `around` still. One level at a time.
    entt::entity sphere_at(entt::registry const& registry, entt::entity around, f64vec3 const& place, f64 clock);

    // Puts every Primary with an orbit where it is at a time, in its Transform,
    // and notes the time.
    void place_primaries(entt::registry& registry, f64 clock);

    // The time of the last place_primaries, 0 before any.
    f64 primaries_clock(entt::registry const& registry);
}
