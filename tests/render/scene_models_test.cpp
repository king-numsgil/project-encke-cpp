#include "core/pch.hpp"

#include "render/scene.hpp"

#include "assets/small_models.hpp"
#include "physics/components.hpp"

#include <catch2/catch_test_macros.hpp>

namespace encke
{
    namespace
    {
        using small_models::Folder;
        using small_models::load_all;

        ModelSpawn spawn_of(ModelHandle model)
        {
            ModelSpawn spawn;
            spawn.model = model;
            return spawn;
        }

        // Where everything drawn is, along x.
        vector<f64> drawn_at(Scene const& scene)
        {
            vector<f64> places;
            for (auto const [entity, world, drawn] : scene.registry.view<WorldTransform const, Renderable const>().each())
            {
                places.push_back(world.position.x);
            }
            std::ranges::sort(places);
            return places;
        }

        // Until every model is spawned; false if they never stop coming.
        bool spawn_all(Scene& scene, AssetManager const& assets)
        {
            for (u32 frame = 0; frame < 10; ++frame)
            {
                scene.update(0.0, assets);
                if (!scene.spawning())
                {
                    return true;
                }
            }
            return false;
        }

        f64quat const kUpright{1.0, 0.0, 0.0, 0.0};

        constexpr char const* kTriangle = R"({ "name": "part", "mesh": 0 })";

        constexpr char const* kHost =
            R"({ "name": "part", "mesh": 0 },
               { "name": "Seat_A", "translation": [2, 0, 0], "extras": { "asset": "seat" } },
               { "name": "Seat_B", "translation": [5, 0, 0], "extras": { "asset": "seat" } })";
    }

    TEST_CASE("a model goes at each marker that names it", "[scene]")
    {
        Folder const folder;
        folder.add("host", kHost, 3, "skin.png");
        folder.add("seat", kTriangle, 1, "skin.png");

        AssetManager assets;
        Scene        scene;
        scene.spawn(f64vec3{10.0, 0.0, 0.0}, kUpright, spawn_of(assets.load_model(folder.file("host"))));
        CHECK(scene.spawning());
        assets.start();
        REQUIRE(load_all(assets));
        REQUIRE(spawn_all(scene, assets));
        CHECK(drawn_at(scene) == vector<f64>{10.0, 12.0, 15.0});
    }

    TEST_CASE("an attachment at a marker replaces what the marker names", "[scene]")
    {
        Folder const folder;
        folder.add("host", kHost, 3, "skin.png");
        folder.add("seat", kTriangle, 1, "skin.png");
        folder.add("stool", R"({ "name": "part", "mesh": 0, "translation": [0.5, 0, 0] })", 1, "skin.png");

        AssetManager assets;
        Scene        scene;
        ModelSpawn   spawn = spawn_of(assets.load_model(folder.file("host")));
        spawn.attachments.push_back({.node      = "Seat_B",
                                     .model     = assets.load_model(folder.file("stool")),
                                     .collision = ModelSpawn::Collision::None});
        scene.spawn(f64vec3{0.0}, kUpright, spawn);
        assets.start();
        REQUIRE(load_all(assets));
        REQUIRE(spawn_all(scene, assets));
        CHECK(drawn_at(scene) == vector<f64>{0.0, 2.0, 5.5});
    }

    TEST_CASE("markers that lead back to their own model end", "[scene]")
    {
        Folder const folder;
        folder.add("a", R"({ "name": "part", "mesh": 0 }, { "name": "B", "extras": { "asset": "b" } })", 2, "skin.png");
        folder.add("b", R"({ "name": "part", "mesh": 0 }, { "name": "A", "extras": { "asset": "a" } })", 2, "skin.png");

        AssetManager assets;
        Scene        scene;
        scene.spawn(f64vec3{0.0}, kUpright, spawn_of(assets.load_model(folder.file("a"))));
        assets.start();
        REQUIRE(load_all(assets));
        REQUIRE(spawn_all(scene, assets));
        CHECK(drawn_at(scene).size() == 2);
    }

    // What physics makes follows the order of the entities.
    TEST_CASE("entities come in one order, however the models load", "[scene]")
    {
        Folder const folder;
        folder.add("one", R"({ "name": "part", "mesh": 0, "translation": [1, 0, 0] })", 1, "skin.png");
        folder.add("two", R"({ "name": "part", "mesh": 0, "translation": [2, 0, 0] })", 1, "skin.png");

        auto const order = [&](bool together) {
            AssetManager assets;
            Scene        scene;
            assets.start();
            ModelHandle const one = assets.load_model(folder.file("one"));
            if (!together)
            {
                REQUIRE(load_all(assets));
            }
            scene.spawn(f64vec3{0.0}, kUpright, spawn_of(one));
            ModelHandle const two = assets.load_model(folder.file("two"));
            scene.spawn(f64vec3{0.0}, kUpright, spawn_of(two));
            if (!together)
            {
                scene.update(0.0, assets);
            }
            REQUIRE(load_all(assets));
            REQUIRE(spawn_all(scene, assets));

            vector<std::pair<u32, f64>> drawn;
            for (auto const [entity, world, part] :
                 scene.registry.view<WorldTransform const, Renderable const>().each())
            {
                drawn.emplace_back(static_cast<u32>(entt::to_entity(entity)), world.position.x);
            }
            std::ranges::sort(drawn);
            return drawn;
        };
        CHECK(order(true) == order(false));
    }

    // A marker's model is spawned an update after the one it is in, so what is
    // spawned before it depends on what has loaded by then, and so do entities.
    TEST_CASE("colliders keep their places in line, however the models load", "[scene]")
    {
        Folder const folder;
        folder.add("host", kHost, 3, "skin.png");
        folder.add("seat", kTriangle, 1, "skin.png");
        folder.add("late", R"({ "name": "part", "mesh": 0, "translation": [9, 0, 0] })", 1, "skin.png");

        // Along x, in line; and the same by entity.
        auto const line = [&](bool together) {
            AssetManager assets;
            Scene        scene;
            assets.start();
            auto const spawn = [&](char const* name, u64 order) {
                ModelSpawn model = spawn_of(assets.load_model(folder.file(name)));
                model.collision  = ModelSpawn::Collision::Mesh;
                model.order      = order;
                scene.spawn(f64vec3{0.0}, kUpright, model);
            };
            spawn("host", 1);
            if (!together)
            {
                REQUIRE(load_all(assets));
                REQUIRE(spawn_all(scene, assets));
            }
            spawn("late", 2);
            REQUIRE(load_all(assets));
            REQUIRE(spawn_all(scene, assets));

            vector<std::pair<u64, f64>> by_order;
            vector<std::pair<u64, f64>> by_entity;
            for (auto const [entity, world, collider] :
                 scene.registry.view<WorldTransform const, physics::StaticCollider const>().each())
            {
                by_order.emplace_back(collider.order, world.position.x);
                by_entity.emplace_back(entt::to_entity(entity), world.position.x);
            }
            std::ranges::sort(by_order);
            std::ranges::sort(by_entity);
            CHECK(by_order.size() == 4);
            CHECK(std::ranges::adjacent_find(by_order, {}, &std::pair<u64, f64>::first) == by_order.end());
            return std::pair{by_order, by_entity};
        };
        auto const together = line(true);
        auto const apart    = line(false);
        CHECK(together.first == apart.first);
        CHECK(together.second != apart.second);
    }
}
