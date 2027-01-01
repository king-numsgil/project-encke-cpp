#include "core/pch.hpp"

#include "render/scene.hpp"

#include "assets/asset_manager.hpp"
#include "core/log.hpp"
#include "physics/components.hpp"
#include "render/mesh.hpp"
#include "render/scene_build.hpp"
#include "terrain/ground_probe.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

// What every scene is made with: placing things, and the update. The builders
// are scene_field.cpp, with its Moon and Sun in scene_bodies.cpp, and
// scene_game.cpp, for what the mods add to either scene; models' nodes become
// entities in scene_models.cpp.
namespace encke
{
    namespace
    {
        // Tessellation of the procedural meshes.
        constexpr u32 kSphereSlices = 48;
        constexpr u32 kSphereStacks = 24;
    }

    void Scene::begin(AssetManager& assets)
    {
        registry.clear();
        ground_.reset();
        made_.clear();
        primaries_.clear();
        frame_    = entt::null;
        camera    = entt::null;
        sensor    = entt::null;
        ship      = entt::null;
        pilot_eye = {};
        ship_id   = 0;
        domes     = 0;
        displays.clear();
        mistake.clear();

        MeshData data;
        build_cube(data.vertices, data.indices);
        cube_mesh = assets.add_mesh("cube", std::move(data));

        data = MeshData{};
        build_sphere(data.vertices, data.indices, kSphereSlices, kSphereStacks);
        sphere_mesh = assets.add_mesh("sphere", std::move(data));
        spheres_    = {{kSphereSlices, sphere_mesh}};

        ev100 = 14.0f;
    }

    entt::entity Scene::add(MeshHandle mesh, f64vec3 position, f64vec3 scale, f32vec3 albedo_srgb,
                            f32 roughness, f32 metallic, f32vec3 emissive)
    {
        entt::entity const entity = registry.create();
        // On its own, by the lowest ground under its footprint's corners, so
        // no edge of it floats on a slope.
        f64vec2 const half{scale.x * 0.5, scale.z * 0.5};
        f64 const     lift = assembly_lift_.value_or(lowest_lift({
            f64vec2{position.x - half.x, position.z - half.y}, f64vec2{position.x + half.x, position.z - half.y},
            f64vec2{position.x - half.x, position.z + half.y}, f64vec2{position.x + half.x, position.z + half.y},
        }));
        registry.emplace<Transform>(entity, Transform{
                                                .position = to_world(position + f64vec3{0.0, lift, 0.0}),
                                                .rotation = rotation_,
                                                .scale    = f32vec3{scale},
                                            });
        registry.emplace<Renderable>(entity, Renderable{
                                                 .mesh      = mesh,
                                                 .material  = MaterialHandle{},
                                                 .albedo    = scene_build::srgb_to_linear(albedo_srgb),
                                                 .roughness = roughness,
                                                 .emissive  = emissive,
                                                 .metallic  = metallic,
                                             });

        // What the scene builds from the unit cube and sphere stands still
        // and collides as the shape it draws.
        if (mesh == cube_mesh)
        {
            registry.emplace<physics::StaticCollider>(
                entity, physics::StaticCollider{
                            .shape = physics::StaticCollider::Shape::Box, .mesh = nullptr, .space = entt::null, .world = true,
                            .order = 0});
        }
        else if (mesh == sphere_mesh)
        {
            registry.emplace<physics::StaticCollider>(
                entity, physics::StaticCollider{
                            .shape = physics::StaticCollider::Shape::Sphere, .mesh = nullptr, .space = entt::null, .world = true,
                            .order = 0});
        }
        return entity;
    }

    entt::entity Scene::add(MeshHandle mesh, f64vec3 position, f64vec3 scale,
                            MaterialHandle material)
    {
        entt::entity const entity = add(mesh, position, scale, f32vec3{1.0f}, 1.0f, 1.0f);
        registry.get<Renderable>(entity).material = material;
        return entity;
    }

    f64 Scene::ground_lift(f64 x, f64 z) const
    {
        if (!ground_)
        {
            return 0.0;
        }

        // Straight down the scene's -Y from well above, onto the ground.
        f64vec3 const           up   = rotation_ * f64vec3{0.0, 1.0, 0.0};
        f64vec3 const           from = ground_origin_ + rotation_ * f64vec3{x, 1'000.0, z};
        optional<f64vec3> const hit  = ground_->hit(from, -up);
        return hit.has_value() ? glm::dot(*hit - ground_origin_, up) : 0.0;
    }

    f64 Scene::lowest_lift(std::initializer_list<f64vec2> supports) const
    {
        f64 lowest = std::numeric_limits<f64>::infinity();
        for (f64vec2 const& support : supports)
        {
            lowest = std::min(lowest, ground_lift(support.x, support.y));
        }
        return supports.size() > 0 ? lowest : 0.0;
    }

    f64vec3 Scene::grounded(f64vec3 const& position) const
    {
        f64 const lift = assembly_lift_.value_or(ground_lift(position.x, position.z));
        return position + f64vec3{0.0, lift, 0.0};
    }

    entt::entity Scene::add_light(entt::entity parent, f64vec3 position, f64vec3 direction,
                                  Light const& light)
    {
        entt::entity const entity = registry.create();
        registry.emplace<Transform>(entity, Transform{
                                                .position = position,
                                                .rotation = look_rotation(direction,
                                                                          f64vec3{0.0, 1.0, 0.0}),
                                                .parent   = parent,
                                            });
        registry.emplace<Light>(entity, light);
        return entity;
    }

    entt::entity Scene::spawn(f64vec3 const& position, f64quat const& orientation,
                              ModelSpawn const& spawn)
    {
        entt::entity const root = registry.create();
        registry.emplace<Transform>(root, Transform{.position = position, .rotation = orientation});
        registry.emplace<ModelSpawn>(root, spawn);
        return root;
    }

    bool Scene::spawning() const
    {
        return !registry.view<ModelSpawn const>().empty();
    }

    void Scene::update(f64 seconds, AssetManager const& assets)
    {
        // Collected first: instantiating creates entities and removes the
        // component being iterated.
        vector<entt::entity> settled;
        for (auto const [root, pending] : registry.view<ModelSpawn const>().each())
        {
            ModelAsset const* const model = assets.model(pending.model);
            if (model == nullptr || model->state != AssetState::Loading)
            {
                settled.push_back(root);
            }
        }

        // In the order the models were asked for, which is the order they
        // load in: so entities come in one order, and what physics makes from
        // them, whether models become Ready in one frame or over several.
        std::ranges::sort(settled, {}, [this](entt::entity root) {
            return std::pair{registry.get<ModelSpawn>(root).model.index, entt::to_entity(root)};
        });

        for (entt::entity const root : settled)
        {
            ModelSpawn const        pending = registry.get<ModelSpawn>(root);
            ModelAsset const* const model   = assets.model(pending.model);
            registry.remove<ModelSpawn>(root);

            if (model != nullptr && model->model.has_value())
            {
                instantiate(root, *model->model, pending);
            }
            else
            {
                log::warn("scene: %s did not load; its root stays empty",
                          model != nullptr ? model->name.c_str() : "a model");
            }
        }

        registry.view<Transform, Spin const>().each([seconds](Transform& transform, Spin const& spin) {
            transform.rotation = spin.base * glm::angleAxis(seconds * spin.rate, glm::normalize(spin.axis));
        });

        // Pinned, the clock stands still, and so do the puffs in a plume.
        f64 const passed = seconds - last_seconds_.value_or(seconds);
        last_seconds_    = seconds;
        for (auto const [entity, plume] : registry.view<Plume>().each())
        {
            f64 const phase = static_cast<f64>(plume.phase) + passed * static_cast<f64>(plume.pulses);
            plume.phase     = static_cast<f32>(phase - std::floor(phase));
        }

        // Last frame's transforms, for motion vectors, are the renderer's to
        // keep, the camera's included.
        compose();
    }

    void Scene::compose()
    {
        propagate_transforms(registry, ship);
    }
}
