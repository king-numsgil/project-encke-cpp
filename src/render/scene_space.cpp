#include "core/pch.hpp"

#include "render/scene.hpp"

#include "assets/asset_manager.hpp"
#include "physics/ship_flight.hpp"
#include "render/mesh.hpp"
#include "render/scene_build.hpp"

// The space scene: the torchship over a plain Earth.
namespace encke
{
    using namespace scene_build;

    namespace
    {
        // Where the ship floats, over the Earth's radius.
        constexpr f64 kSpaceAltitude = 400'000.0;
    }

    void Scene::build_space(AssetManager& assets)
    {
        begin(assets);
        assembly_lift_.reset();

        f64vec3 const earth_centre = kWorldOrigin + f64vec3{0.0, -kEarthRadius, 0.0};
        f64vec3 const sun          = sun_direction();

        // Over the ground 50 degrees north of where the Sun is overhead, so
        // it stands 40 degrees up, and facing east. The Earth turns east, a
        // positive turn about north.
        f64vec3 const north{0.0, 1.0, 0.0};
        f64vec3 const east = glm::normalize(glm::cross(north, sun));
        f64vec3 const up   = glm::angleAxis(-50.0 * kPi / 180.0, east) * sun;

        // The bow (+Y) ahead, the pilot's up, lying back (-Z), away from the
        // Earth; then the nose down to the horizon, which from here is 20
        // degrees under level, so the domes show it.
        constexpr f64 kNoseDown = 20.0 * kPi / 180.0;
        f64vec3 const right     = glm::cross(east, up);
        f64quat const down      = glm::angleAxis(-kNoseDown, right);
        f64vec3 const bow       = down * east;
        f64vec3 const back      = down * -up;

        origin_   = earth_centre + up * (kEarthRadius + kSpaceAltitude);
        rotation_ = glm::normalize(glm::quat_cast(f64mat3{glm::cross(bow, back), bow, back}));

        // The Earth without its terrain: a sphere of one colour under its
        // air. Finer than the props' sphere, whose facets would cut 14 km
        // into the horizon; these cut 120 m.
        {
            f32vec3 const ocean = srgb_to_linear(f32vec3{0.22f, 0.33f, 0.42f});

            MeshData data;
            build_sphere(data.vertices, data.indices, 512, 256);
            entt::entity const earth = registry.create();
            registry.emplace<Transform>(
                earth, Transform{.position = earth_centre, .scale = f32vec3{f64vec3{2.0 * kEarthRadius}}});
            registry.emplace<Renderable>(earth, Renderable{
                                                    .mesh      = assets.add_mesh("planet", std::move(data)),
                                                    .material  = MaterialHandle{},
                                                    .albedo    = ocean,
                                                    .roughness = 0.9f,
                                                    .emissive  = f32vec3{0.0f},
                                                    .metallic  = 0.0f,
                                                });
            // It pulls on nothing: the ship floats where it is left until
            // there are orbits to put it in.
            registry.emplace<Body>(earth, Body{
                                              .radius          = kEarthRadius,
                                              .centre          = f64vec3{0.0},
                                              .ground_albedo   = ocean,
                                              .sky_fill        = 0.1f,
                                              .surface_gravity = 0.0,
                                          });
            registry.emplace<Atmosphere>(earth);
        }

        // Nor does the Moon, which would be the only thing that did.
        registry.get<Body>(add_moon(earth_centre, sun)).surface_gravity = 0.0;
        add_sun(sun);

        add_torchship(assets, origin_, rotation_);
        registry.emplace<physics::ShipFlight>(ship).id = 1;

        camera = registry.create();
        registry.emplace<Transform>(camera, pilot_eye);
        registry.emplace<Camera>(camera);
    }
}
