#include "core/pch.hpp"

#include "render/scene.hpp"

#include "assets/asset_manager.hpp"
#include "core/log.hpp"
#include "physics/components.hpp"
#include "render/pixels.hpp"
#include "render/scene_build.hpp"
#include "terrain/ground_probe.hpp"
#include "terrain/planet.hpp"

#include <algorithm>
#include <cmath>

// The test scene: the field of props on a floor flattened into the terrain.
namespace encke
{
    using namespace scene_build;

    namespace
    {
        // The site, in the Earth's frame: an F3 pose on rolling sand and
        // gravel 930 km from the north pole, 81.6 degrees north, facing
        // across the ground the field stands on. It was taken from the
        // pole's ground, 72 m above the sphere, which is added back here.
        // The start camera stands where it stood and faces the way it faced.
        f64vec3 const kSiteEye{754'145.8628, 6'371'072.0 - 67'217.7477, 532'417.6535};
        f64vec3 const kSiteHeading{-1.3984, 1.8591, -9.7257};

        // The start camera, in the scene's frame: this far from the middle of
        // the field, turned this far about +Y from facing -Z.
        constexpr f64 kStartDistance = 16.0;
        constexpr f64 kStartFacing   = 0.25;

        // The floor the field stands on, flattened into the ground: level
        // across its radius, easing back to the terrain over the blend, cut
        // and filled up to its reach above and below. The far masts stand
        // 50 m out.
        constexpr f64 kFloorRadius = 64.0;
        constexpr f64 kFloorBlend  = 48.0;
        constexpr f64 kFloorReach  = 100.0;

        // The Earth's terrain noise.
        constexpr i32 kTerrainSeed = 1337;

        // Degrees above the horizon at a point whose up is `up`.
        f64 elevation_degrees(f64vec3 const& direction, f64vec3 const& up)
        {
            return std::asin(glm::dot(glm::normalize(direction), up)) * 180.0 / kPi;
        }

        f32 cos_degrees(f64 degrees)
        {
            return static_cast<f32>(std::cos(degrees * kPi / 180.0));
        }

        // The ground over a floor-sized disk: its mean height along `up` from
        // `middle`, which is where the floor goes so that it cuts about as
        // much as it fills, and the most it strays from that out to the
        // blend's edge.
        struct Level
        {
            f64 mean   = 0.0;
            f64 spread = 0.0;
        };

        Level level_ground(terrain::GroundProbe const& probe, f64vec3 const& middle, f64quat const& frame)
        {
            f64vec3 const up = frame * f64vec3{0.0, 1.0, 0.0};

            // Rings a quarter of the radius apart, out to the blend's edge.
            vector<f64> inside;
            vector<f64> all;
            for (u32 ring = 0; static_cast<f64>(ring) * 0.25 * kFloorRadius <= kFloorRadius + kFloorBlend; ++ring)
            {
                f64 const radius = static_cast<f64>(ring) * 0.25 * kFloorRadius;
                u32 const around = ring == 0 ? 1 : 16;
                for (u32 index = 0; index < around; ++index)
                {
                    f64 const     angle  = 2.0 * kPi * static_cast<f64>(index) / static_cast<f64>(around);
                    f64vec3 const offset = frame * f64vec3{radius * std::cos(angle), 0.0, radius * std::sin(angle)};
                    optional<f64vec3> const hit = probe.hit(middle + offset + up * 1'000.0, -up);
                    if (!hit.has_value())
                    {
                        continue;
                    }
                    f64 const height = glm::dot(*hit - middle, up);
                    all.push_back(height);
                    if (radius <= kFloorRadius)
                    {
                        inside.push_back(height);
                    }
                }
            }

            Level level;
            for (f64 const height : inside)
            {
                level.mean += height / static_cast<f64>(inside.size());
            }
            for (f64 const height : all)
            {
                level.spread = std::max(level.spread, std::abs(height - level.mean));
            }
            return level;
        }

        // The test scene's ambientCG sets and how many metres one repeat
        // covers, across and down; see assets/textures/CREDITS.md.
        struct Materials
        {
            MaterialHandle concrete;
            MaterialHandle planks;
            MaterialHandle painted_metal;
            MaterialHandle rusted_metal;
            MaterialHandle metal_plates;
        };

        Materials load_materials(AssetManager& assets)
        {
            return Materials{
                .concrete      = assets.load_ambientcg("Concrete034", f32vec2{1.1f, 0.55f}),
                .planks        = assets.load_ambientcg("Planks037A", f32vec2{2.0f}),
                .painted_metal = assets.load_ambientcg("PaintedMetal006", f32vec2{1.5f}),
                .rusted_metal  = assets.load_ambientcg("Metal041B", f32vec2{1.0f}),
                .metal_plates  = assets.load_ambientcg("MetalPlates013", f32vec2{1.6f}),
            };
        }
    }

    void Scene::build_test_planet(AssetManager& assets, u32 terrain_lod)
    {
        begin(assets);

        Materials const  materials = load_materials(assets);
        MeshHandle const cube      = cube_mesh;
        MeshHandle const sphere    = sphere_mesh;
        crate_material             = materials.planks;

        // The Earth is terrain, meshed by terrain::TerrainOctree about its
        // entity's origin, so the entity sits at the centre, a radius below
        // kWorldOrigin, the pole of the sphere. The scene's frame stands on
        // the site: +Y is the ground's up there, and the field is laid out on
        // a floor flattened into the terrain, level at the ground's mean
        // height, as the finest LOD meshes it. Ground albedo is a guess at
        // the terrain's average colour.
        f64vec3 const earth_centre = kWorldOrigin + f64vec3{0.0, -kEarthRadius, 0.0};
        {
            terrain::BodyTerrain terrain = terrain::example_planet(kTerrainSeed);

            // The frame: +Y up, and turned so that the start camera, kStartFacing
            // about +Y and kStartDistance out, faces along the site's heading.
            f64vec3 const up      = glm::normalize(kSiteEye);
            f64vec3 const heading = glm::normalize(kSiteHeading - up * glm::dot(kSiteHeading, up));
            rotation_             = look_rotation(heading, up) * glm::angleAxis(-kStartFacing, f64vec3{0.0, 1.0, 0.0});

            f64vec3 middle = kSiteEye + heading * kStartDistance;
            {
                terrain::GroundProbe const plain{terrain, terrain_lod};
                Level const                level = level_ground(plain, middle, rotation_);
                middle += up * level.mean;
                log::info("scene: the floor cuts and fills up to %.1f m", level.spread);
            }
            terrain.modifiers.flattens.push_back(terrain::Flatten{
                .centre = middle,
                .up     = up,
                .radius = kFloorRadius,
                .blend  = kFloorBlend,
                .reach  = kFloorReach,
            });

            // Everything placed from here on is also stood on the ground under
            // its own x and z (grounded), which is level on the floor.
            origin_        = earth_centre + middle;
            ground_origin_ = middle;
            ground_        = std::make_shared<terrain::GroundProbe const>(terrain, terrain_lod);

            // What the ground's materials start from there, for tuning, and
            // how steep the blend made the field, which the octree's cull
            // trusts to stay under kTerrainCullFactor.
            {
                terrain::TerrainSampler sampler{terrain};
                terrain::TerrainSampler plain{terrain::example_planet(kTerrainSeed)};
                u32 const               octaves  = terrain::octaves_for_voxel(sampler.octaves(),
                                                                              terrain.voxel_size(terrain_lod));
                f64                     steepest = 0.0;
                f64                     unedited = 0.0;
                for (f64 const across : {0.25, 0.5, 0.75})
                {
                    for (u32 index = 0; index < 32; ++index)
                    {
                        f64 const     angle  = 2.0 * kPi * static_cast<f64>(index) / 32.0;
                        f64 const     radius = kFloorRadius + across * kFloorBlend;
                        f64vec3 const above  = middle + rotation_ * f64vec3{radius * std::cos(angle), 1'000.0,
                                                                            radius * std::sin(angle)};
                        if (optional<f64vec3> const hit = ground_->hit(above, -up))
                        {
                            f64 const voxel = terrain.voxel_size(terrain_lod);
                            steepest = std::max(steepest, static_cast<f64>(glm::length(
                                                              sampler.sample_point(*hit, voxel, octaves).gradient)));
                            unedited = std::max(unedited, static_cast<f64>(glm::length(
                                                              plain.sample_point(*hit, voxel, octaves).gradient)));
                        }
                    }
                }
                log::info("scene: the field's gradient where the floor blends reaches %.2f, %.2f unflattened",
                          steepest, unedited);

                array<f32, 1> const     zero{{0.0f}};
                array<f32, 1>           temperature{};
                array<f32, 1>           moisture{};
                sampler.sample_climate(middle, terrain.voxel_size(terrain_lod), zero, zero, zero, temperature, moisture);
                log::info("scene: climate channels at the floor: temperature %+.1f, moisture %.2f",
                          static_cast<f64>(temperature[0]), static_cast<f64>(moisture[0]));
            }

            entt::entity const earth = registry.create();
            registry.emplace<Transform>(earth, Transform{.position = earth_centre});
            registry.emplace<Body>(earth, Body{
                                              .radius        = kEarthRadius,
                                              .centre        = f64vec3{0.0},
                                              .ground_albedo   = f32vec3{0.25f},
                                              .sky_fill        = 0.1f,
                                              .surface_gravity = 9.81,
                                          });
            registry.emplace<terrain::PlanetTerrain>(
                earth, terrain::PlanetTerrain{.terrain = std::make_shared<terrain::BodyTerrain>(std::move(terrain))});
            registry.emplace<Atmosphere>(earth);
        }

        f64vec3 const sun = sun_direction();
        f64vec3 const up  = rotation_ * f64vec3{0.0, 1.0, 0.0};

        entt::entity const moon = add_moon(earth_centre, sun);
        log::info("scene: over the floor the Sun stands %.1f degrees up and the Moon %.1f",
                  elevation_degrees(sun, up),
                  elevation_degrees(registry.get<Transform>(moon).position - origin_, up));
        add_sun(sun);

        // Textured and flat objects side by side: the colonnade, the spheres
        // but one, the showpiece and the lamps keep flat materials.
        f32vec3 const slate{0.30f, 0.33f, 0.38f};
        f32vec3 const white{0.85f, 0.85f, 0.85f};

        // A tower: its shadow runs ~50 m across the field at this sun angle,
        // through every cascade.
        add(cube, {-9.0, 6.0, -7.0}, {1.6, 12.0, 1.6}, materials.concrete);

        // A colonnade: striped shadows, and fine detail for the near cascade.
        assembly_lift_ = lowest_lift({f64vec2{-6.0, 6.0}, f64vec2{5.2, 6.0}});
        for (i32 index = 0; index < 8; ++index)
        {
            f64 const x = -6.0 + 1.6 * static_cast<f64>(index);
            add(cube, {x, 1.5, 6.0}, {0.35, 3.0, 0.35}, white, 0.6f, 0.0f);
        }
        add(cube, {-0.4, 3.15, 6.0}, {12.0, 0.3, 0.8}, white, 0.6f, 0.0f);

        // A gateway.
        assembly_lift_ = lowest_lift({f64vec2{7.0, -3.0}, f64vec2{7.0, 1.0}});
        add(cube, {7.0, 2.0, -3.0}, {0.8, 4.0, 0.8}, materials.metal_plates);
        add(cube, {7.0, 2.0, 1.0}, {0.8, 4.0, 0.8}, materials.metal_plates);
        add(cube, {7.0, 4.3, -1.0}, {1.0, 0.6, 5.0}, materials.metal_plates);
        assembly_lift_.reset();

        // A table: a slab on legs, whose underside only a spot can light.
        f64vec3 const table{-3.0, 1.0, -2.0};
        f64 const     table_thickness = 0.12;
        assembly_lift_ = lowest_lift({f64vec2{-4.3, -2.75}, f64vec2{-4.3, -1.25},
                                      f64vec2{-1.7, -2.75}, f64vec2{-1.7, -1.25}});
        add(cube, table, {3.0, table_thickness, 1.8}, materials.planks);
        for (f64 const x : {-4.3, -1.7})
        {
            for (f64 const z : {-2.75, -1.25})
            {
                add(cube, {x, 0.47, z}, {0.12, 0.94, 0.12}, materials.planks);
            }
        }

        // The glTF sample helmet, life-size, resting on the table and
        // turned three-quarters toward the camera's starting point. glTF
        // models face +Z. If it fails to load the table stays empty.
        {
            constexpr f64 kHelmetWidth = 0.32;   // metres, across its widest axis
            constexpr f64 kHelmetYaw   = 0.9;    // radians about +Y

            // The visor's glow, in cd/m^2 for an emissive factor of 1:
            // bright enough to read in daylight, well under the lamp heads.
            constexpr f32 kVisorLuminance = 2.0e4f;

            f64vec3 const top{table.x, table.y + table_thickness * 0.5, table.z};
            spawn(to_world(grounded(top)), rotation_ * glm::angleAxis(kHelmetYaw, f64vec3{0.0, 1.0, 0.0}),
                  ModelSpawn{
                      .model = assets.load_model(asset_path("models/DamagedHelmet/DamagedHelmet.glb")),
                      .fit          = kHelmetWidth,
                      .rest_on_root = true,
                      .luminance    = kVisorLuminance,
                      .collision        = ModelSpawn::Collision::None,
                      .no_collision     = {},
                      .collision_space  = entt::null,
                      .collide_in_world = true,
                      .shapes_ship      = entt::null,
                      .indoors          = false,
                      .attachments      = {},
                  });
        }

        // The torchship, standing on its tail at the floor's south side, a
        // user's F3 pose where they walked: its bow is up unturned. Its root
        // is lowered onto the floor by its hull's lowest point, kShipKeel
        // above the origin.
        {
            constexpr f64 kShipKeel = 0.23;
            add_torchship(assets, to_world(grounded(f64vec3{1.3218, -kShipKeel, 43.607})), rotation_);
        }

        // Crates, the small one stacked across the other two.
        assembly_lift_ = lowest_lift({f64vec2{2.0, -6.0}, f64vec2{3.1, -6.4}});
        add(cube, {2.0, 0.5, -6.0}, {1.0, 1.0, 1.0}, materials.rusted_metal);
        add(cube, {3.1, 0.4, -6.4}, {0.8, 0.8, 0.8}, materials.painted_metal);
        add(cube, {2.5, 1.3, -6.1}, {0.6, 0.6, 0.6}, materials.painted_metal);
        assembly_lift_.reset();
        add(cube, {-6.0, 0.75, 1.5}, {1.5, 1.5, 1.5}, materials.concrete);
        add(cube, {11.0, 1.0, 5.0}, {2.0, 2.0, 3.0}, materials.metal_plates);

        // Spheres, rough to mirror, and one textured to show the sphere's
        // mapping.
        add(sphere, {0.0, 1.0, 0.0}, f64vec3{2.0}, {0.92f, 0.78f, 0.52f}, 0.2f, 1.0f);
        add(sphere, {-2.0, 0.4, 2.5}, f64vec3{0.8}, {0.8f, 0.2f, 0.15f}, 0.5f, 0.0f);
        add(sphere, {4.0, 0.6, 2.0}, f64vec3{1.2}, white, 0.1f, 0.0f);
        add(sphere, {-11.0, 2.5, 3.0}, f64vec3{5.0}, materials.concrete);
        add(sphere, {5.5, 0.3, -8.0}, f64vec3{0.6}, {0.2f, 0.5f, 0.9f}, 0.3f, 0.0f);

        // A spinning showpiece on a plinth, so some shadow moves.
        add(cube, {-4.0, 0.5, -9.0}, {1.2, 1.0, 1.2}, materials.concrete);
        {
            entt::entity const spinner = add(cube, {-4.0, 2.2, -9.0}, f64vec3{1.2},
                                             {0.92f, 0.78f, 0.52f}, 0.25f, 1.0f);
            registry.emplace<Spin>(spinner, Spin{.rate = 0.5, .axis = f64vec3{0.35, 1.0, 0.15}, .base = rotation_});
            // It turns, and a static collider would not.
            registry.remove<physics::StaticCollider>(spinner);
        }

        // Spot masts: four in the field, each aimed at something, and two far
        // out whose shadows only switch on as the camera comes within range.
        struct Mast
        {
            f64vec3 base;
            f64vec3 target;
            f32vec3 colour_srgb;
            f64     shadow_range;
        };

        Mast const masts[]{
            {{-1.0, 0.0, -12.0}, {-3.0, 0.0, -2.0}, {1.0f, 0.95f, 0.85f}, 40.0},
            {{10.0, 0.0, 9.0}, {3.0, 0.0, 5.0}, {0.55f, 0.75f, 1.0f}, 40.0},
            {{-12.0, 0.0, 10.0}, {-5.0, 0.0, 5.0}, {1.0f, 0.7f, 0.35f}, 40.0},
            {{12.0, 0.0, -9.0}, {6.0, 0.0, -2.0}, {1.0f, 0.95f, 0.85f}, 40.0},
            {{40.0, 0.0, -30.0}, {30.0, 0.0, -22.0}, {1.0f, 0.4f, 0.3f}, 35.0},
            {{-38.0, 0.0, -32.0}, {-28.0, 0.0, -24.0}, {0.4f, 1.0f, 0.5f}, 35.0},
        };

        constexpr f64 kMastHeight = 8.0;

        for (Mast const& mast : masts)
        {
            add(cube, mast.base + f64vec3{0.0, kMastHeight * 0.5, 0.0},
                {0.2, kMastHeight, 0.2}, materials.rusted_metal);

            f64vec3 const head = mast.base + f64vec3{0.0, kMastHeight + 0.3, 0.0};
            f32vec3 const tint = srgb_to_linear(mast.colour_srgb);
            entt::entity const lamp = add(cube, head, f64vec3{0.5, 0.4, 0.5},
                                          {0.1f, 0.1f, 0.1f}, 0.5f, 0.0f, tint * 2.0e5f);

            // Under the lamp head, which is unrotated, so directions in its
            // frame are the scene's: 5 cm below its bottom face and 5 cm
            // above the pole's top, shifted 0.2 m toward the target so the
            // pole is behind it. On the pole's axis the light sat in the
            // plane of its top face, which the spot map saw edge-on and
            // clamped onto the near plane, cutting the pool in half.
            f64vec3 toward = mast.target - head;
            toward.y       = 0.0;
            f64vec3 const hang = glm::normalize(toward) * 0.2 + f64vec3{0.0, -0.25, 0.0};
            add_light(lamp, hang, grounded(mast.target) - (grounded(head) + hang),
                      Light{
                          .colour       = tint,
                          .intensity    = 2.0e6f,
                          .radius       = 30.0f,
                          .cos_inner    = cos_degrees(20.0),
                          .cos_outer    = cos_degrees(30.0),
                          .casts_shadow = true,
                          .shadow_range = mast.shadow_range,
                      });
        }

        // Low coloured lamps in a ring, for the clusters to sort. Dim against
        // the sun; they show in the shade.
        f32vec3 const lamp_colours[]{
            srgb_to_linear(f32vec3{1.0f, 0.12f, 0.08f}),
            srgb_to_linear(f32vec3{0.15f, 0.85f, 1.0f}),
            srgb_to_linear(f32vec3{1.0f, 0.8f, 0.3f}),
        };

        constexpr u32 kLamps = 24;
        for (u32 index = 0; index < kLamps; ++index)
        {
            f64 const angle  = 2.0 * kPi * static_cast<f64>(index) / static_cast<f64>(kLamps);
            f64 const ring   = index % 2 == 0 ? 14.0 : 18.0;
            f64vec3 const at{ring * std::cos(angle), 0.0, ring * std::sin(angle)};
            f32vec3 const colour = lamp_colours[index % 3];

            add(cube, at + f64vec3{0.0, 0.4, 0.0}, {0.1, 0.8, 0.1}, slate, 0.5f, 0.6f);
            entt::entity const bulb = add(sphere, at + f64vec3{0.0, 0.9, 0.0},
                                          f64vec3{0.2}, {0.1f, 0.1f, 0.1f}, 0.5f, 0.0f,
                                          colour * 1.0e5f);

            // A point light has no facing; any direction will do.
            add_light(bulb, f64vec3{0.0}, f64vec3{0.0, -1.0, 0.0},
                      Light{.colour = colour, .intensity = 8000.0f, .radius = 7.0f});
        }

        // Standing at the site's pose at eye height, facing across the field.
        camera = registry.create();
        registry.emplace<Transform>(
            camera, Transform{
                        .position = to_world(grounded(f64vec3{kStartDistance * std::sin(kStartFacing), 1.7,
                                                              kStartDistance * std::cos(kStartFacing)})),
                        .rotation = rotation_ * glm::angleAxis(kStartFacing, f64vec3{0.0, 1.0, 0.0}) *
                                    glm::angleAxis(-0.08, f64vec3{1.0, 0.0, 0.0}),
                    });
        registry.emplace<Camera>(camera);
    }
}
