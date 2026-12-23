#include "core/pch.hpp"

#include "render/scene.hpp"

#include "assets/asset_manager.hpp"
#include "physics/components.hpp"
#include "render/pixels.hpp"
#include "render/scene_build.hpp"

#include <cmath>

// What both scenes have: the Moon, the Sun and the torchship.
namespace encke
{
    using namespace scene_build;

    namespace
    {
        // The Sun: 3.75e28 lm spread over 4 pi sr, which gives ~1.3e5 lux at
        // 1 AU.
        constexpr f64 kSunIntensity = 2.98e27;

        // The ecliptic's tilt to the equator, and the Moon's orbit's to the
        // ecliptic.
        constexpr f64 kObliquity       = 23.44 * kPi / 180.0;
        constexpr f64 kMoonInclination = 5.145 * kPi / 180.0;

        // The Moon's direction from the Earth's centre, with the Sun's.
        // Where the Sun stands on the ecliptic follows from its declination
        // (the spring one of the two that fit); the Moon is at first quarter,
        // 90 degrees east of it along the ecliptic, and at the north of its
        // orbit. Its lit half faces the Sun, so it shows as a half moon.
        f64vec3 moon_direction(f64vec3 const& sun)
        {
            f64vec3 const north{0.0, 1.0, 0.0};
            f64 const     sun_longitude = std::asin(sun.y / std::sin(kObliquity));
            f64 const     sun_ascension = std::atan2(std::cos(kObliquity) * std::sin(sun_longitude),
                                                     std::cos(sun_longitude));

            // The equator's axes: the equinox, the Sun's meridian turned back
            // west by its right ascension, and east of it. The Earth turns
            // east, a positive turn about north.
            f64vec3 const meridian = glm::normalize(sun - north * sun.y);
            f64vec3 const equinox  = glm::angleAxis(-sun_ascension, north) * meridian;
            f64vec3 const east     = glm::cross(north, equinox);

            f64 const longitude = sun_longitude + 0.5 * kPi;
            f64 const latitude  = kMoonInclination;
            f64 const x = std::cos(latitude) * std::cos(longitude);
            f64 const y = std::cos(latitude) * std::sin(longitude) * std::cos(kObliquity) -
                          std::sin(latitude) * std::sin(kObliquity);
            f64 const z = std::cos(latitude) * std::sin(longitude) * std::sin(kObliquity) +
                          std::sin(latitude) * std::cos(kObliquity);
            return equinox * x + east * y + north * z;
        }
    }

    entt::entity Scene::add_moon(f64vec3 const& earth_centre, f64vec3 const& sun_direction)
    {
        // At its real distance from the Earth's centre, where moon_direction
        // puts it. Half a degree across: a few pixels. Its environment is
        // its own grey regolith, for anyone who flies there.
        f32vec3 const regolith{0.36f, 0.35f, 0.33f};

        // Not stood on anything.
        assembly_lift_ = 0.0;
        entt::entity const moon =
            add(sphere_mesh, f64vec3{0.0}, f64vec3{2.0 * kMoonRadius}, regolith, 0.95f, 0.0f);
        assembly_lift_.reset();
        registry.get<Transform>(moon).position = earth_centre + moon_direction(sun_direction) * kEarthMoonDistance;
        // A body, not a prop: nothing walks on it from here.
        registry.remove<physics::StaticCollider>(moon);

        registry.emplace<Body>(moon, Body{
                                         .radius          = kMoonRadius,
                                         .centre          = f64vec3{0.0},
                                         .ground_albedo   = srgb_to_linear(regolith),
                                         .sky_fill        = 0.1f,
                                         .surface_gravity = 1.62,
                                     });
        return moon;
    }

    void Scene::add_sun(f64vec3 const& direction)
    {
        // Not drawn: only its light is.
        entt::entity const sun = registry.create();
        registry.emplace<Transform>(sun, Transform{.position = origin_ + direction * kAstronomicalUnit});
        registry.emplace<Star>(sun, Star{
                                        .luminous_intensity = kSunIntensity,
                                        .colour             = f32vec3{1.0f, 0.97f, 0.93f},
                                    });
    }

    void Scene::add_torchship(AssetManager& assets, f64vec3 const& position, f64quat const& orientation)
    {
        // 35 m tall, its +Y the bow. The interior hangs under the hull's
        // root, so it goes wherever the hull does. The bridge's two control
        // seats are their own asset, placed at nodes.
        //
        // The ship is a physics::ShipSpace: in the world it is a dynamic
        // body of its wet mass, the compound of the exterior's `COL_` convex
        // slabs and boxes (doors closed, turrets and all). Aboard is its own
        // space, whose volume is the interior's
        // `VOL_` pieces: one per deck zone and one through each walkable
        // door, standing out past the closed leaves so a body walking in
        // switches spaces before the hull stops it. The decks collide there
        // as their own triangles, less their doors, hatches, view domes and
        // ladder, which have joints; the seats as a convex hull per part.
        constexpr f64 kWetMass = 270'000.0;   // kg, full tanks

        // Emission at a strength of 1; the panels are exported at 6 and
        // the screens under 3.
        constexpr f32 kShipLuminance = 500.0f;

        ModelHandle const seat = assets.load_model(asset_path("torchship/seat/control_seat.gltf"));
        ship = spawn(position, orientation,
                     ModelSpawn{
                         .model            = assets.load_model(asset_path("torchship/torchship.gltf")),
                         .scale            = 1.0,
                         .fit              = std::nullopt,
                         .rest_on_root     = false,
                         .luminance        = kShipLuminance,
                         .collision        = ModelSpawn::Collision::None,
                         .no_collision     = {},
                         .collision_space  = entt::null,
                         .collide_in_world = true,
                         .shapes_ship      = entt::null,
                         .indoors          = false,
                         .attachments      = {},
                     });
        registry.get<ModelSpawn>(ship).shapes_ship = ship;
        registry.emplace<physics::ShipSpace>(ship, physics::ShipSpace{.mass = kWetMass});

        entt::entity const interior =
            spawn(f64vec3{0.0}, f64quat{1.0, 0.0, 0.0, 0.0},
                  ModelSpawn{
                      .model            = assets.load_model(asset_path("torchship/torchship_interior.gltf")),
                      .scale            = 1.0,
                      .fit              = std::nullopt,
                      .rest_on_root     = false,
                      .luminance        = kShipLuminance,
                      .collision        = ModelSpawn::Collision::Mesh,
                      .no_collision     = {},
                      .collision_space  = ship,
                      .collide_in_world = false,
                      .shapes_ship      = ship,
                      .indoors          = true,
                      .attachments      = {
                          {.node = "Seat_Pilot", .model = seat, .collision = ModelSpawn::Collision::Hulls},
                          {.node = "Seat_Tactical", .model = seat, .collision = ModelSpawn::Collision::Hulls},
                      },
                  });
        registry.get<Transform>(interior).parent = ship;

        // The sensor the bridge's view domes show, at the bow: 10 cm
        // past the tip of the spike the hull ends in, 35.3 m up the ship,
        // clear of the hull. It looks along the direction of travel, the
        // ship's +Y, with the ship's -Z its up: the pilot's view lying
        // back in the seat for a burn, head toward -Z, eyes toward the
        // bow. The dome's middle is then 15 degrees off the bow, toward -Z.
        constexpr f64 kSensorHeight = 35.4;
        sensor = registry.create();
        registry.emplace<Transform>(
            sensor, Transform{.position = f64vec3{0.0, kSensorHeight, 0.0},
                              .rotation = glm::angleAxis(-0.5 * kPi, f64vec3{1.0, 0.0, 0.0}),
                              .parent   = ship});
        registry.emplace<Camera>(sensor);

        // Dome_Pilot's `eye`, the centre of the dome's sphere, from its
        // hinge, facing the ship's +Z as the seat does.
        pilot_eye = Transform{
            .position = f64vec3{0.0, 26.08, 1.55} + f64vec3{0.0, 0.632, -0.091},
            .rotation = look_rotation(f64vec3{0.0, 0.0, 1.0}, f64vec3{0.0, 1.0, 0.0}),
            .parent   = ship,
        };
    }
}
