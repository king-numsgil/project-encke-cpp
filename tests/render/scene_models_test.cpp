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
                                     .collision = ModelSpawn::Collision::None,
                                     .displays  = {},
                                     .dome      = nullopt});
        scene.spawn(f64vec3{0.0}, kUpright, spawn);
        assets.start();
        REQUIRE(load_all(assets));
        REQUIRE(spawn_all(scene, assets));
        CHECK(drawn_at(scene) == vector<f64>{0.0, 2.0, 5.5});
    }

    TEST_CASE("two of one model on a ship have displays of their own", "[scene]")
    {
        Folder const folder;
        folder.add("deck", R"({ "name": "part", "mesh": 0 },
                              { "name": "Seat_A", "translation": [2, 0, 0] },
                              { "name": "Seat_B", "translation": [5, 0, 0] })", 3, "skin.png");
        folder.add("seat", R"({ "name": "panel", "mesh": 0, "extras": { "screen": "seat_left" } })", 1, "skin.png");

        auto const seat = [&](char const* node) {
            return ShipPlan::Model{.file      = folder.file("seat"),
                                   .position  = f64vec3{0.0},
                                   .indoors   = true,
                                   .collision = ModelSpawn::Collision::None,
                                   .on        = 0,
                                   .node      = node};
        };
        ShipPlan plan;
        plan.id      = 1;
        plan.players = true;
        plan.mass    = 1.0;
        plan.models  = {{.file      = folder.file("deck"),
                         .position  = f64vec3{0.0},
                         .indoors   = true,
                         .collision = ModelSpawn::Collision::None,
                         .on        = nullopt,
                         .node      = {}},
                        seat("Seat_A"), seat("Seat_B")};
        plan.displays = {{.name = "a_left", .model = 1, .screen = "seat_left", .size = f32vec2{0.2f, 0.2f}},
                         {.name = "b_left", .model = 2, .screen = "seat_left", .size = f32vec2{0.3f, 0.2f}}};

        AssetManager assets;
        Scene        scene;
        scene.add_ship(assets, plan);

        // Nobody here is aboard this one, whose displays stay dark.
        ShipPlan other = plan;
        other.id       = 2;
        other.players  = false;
        other.position = f64vec3{100.0, 0.0, 0.0};
        scene.add_ship(assets, other);

        assets.start();
        REQUIRE(load_all(assets));
        REQUIRE(spawn_all(scene, assets));

        CHECK(scene.mistake.empty());
        CHECK(scene.ship_id == 1);
        REQUIRE(scene.displays.size() == 2);
        CHECK(scene.displays[1].name == "b_left");
        CHECK(scene.displays[0].region != scene.displays[1].region);

        vector<std::pair<f64, f32vec4>> shown;
        for (auto const [entity, world, screen] :
             scene.registry.view<WorldTransform const, InstrumentScreen const>().each())
        {
            shown.emplace_back(world.position.x, screen.region);
        }
        std::ranges::sort(shown, {}, &std::pair<f64, f32vec4>::first);
        REQUIRE(shown.size() == 2);
        CHECK(shown[0].first == 2.0);
        CHECK(shown[0].second == instruments::uv_region(scene.displays[0].region));
        CHECK(shown[1].first == 5.0);
        CHECK(shown[1].second == instruments::uv_region(scene.displays[1].region));

        // Each goes dark by its own place; one not told of keeps its light.
        auto const lit = [&] {
            vector<std::pair<u32, bool>> all;
            for (auto const [entity, screen] : scene.registry.view<InstrumentScreen const>().each())
            {
                all.emplace_back(screen.index, screen.lit);
            }
            std::ranges::sort(all);
            return all;
        };
        scene.set_lit(array<u8, 2>{{1, 0}}, {});
        CHECK(lit() == vector<std::pair<u32, bool>>{{0, true}, {1, false}});
        scene.set_lit(array<u8, 1>{{0}}, {});
        CHECK(lit() == vector<std::pair<u32, bool>>{{0, false}, {1, true}});
    }

    TEST_CASE("a display its model has no screen for, or too many of them, is a mistake", "[scene]")
    {
        Folder const folder;
        folder.add("seat", R"({ "name": "panel", "mesh": 0, "extras": { "screen": "seat_left" } })", 1, "skin.png");

        ShipPlan plan;
        plan.id      = 1;
        plan.players = true;
        plan.mass    = 1.0;
        plan.models  = {{.file      = folder.file("seat"),
                         .position  = f64vec3{0.0},
                         .indoors   = true,
                         .collision = ModelSpawn::Collision::None,
                         .on        = nullopt,
                         .node      = {}}};
        plan.displays = {{.name = "left", .model = 0, .screen = "seat_lfet", .size = f32vec2{0.2f}}};

        AssetManager assets;
        Scene        scene;
        scene.add_ship(assets, plan);
        CHECK(scene.mistake.empty());
        assets.start();
        REQUIRE(load_all(assets));
        REQUIRE(spawn_all(scene, assets));
        CHECK(scene.mistake.contains("seat_lfet"));

        // Known at once, and gone with the game.
        scene.begin_game();
        CHECK(scene.mistake.empty());
        plan.displays.assign(40, {.name = "left", .model = 0, .screen = "seat_left", .size = f32vec2{0.2f}});
        scene.add_ship(assets, plan);
        CHECK(scene.mistake.contains("no room"));
    }

    TEST_CASE("what glows on a ship is found by its material, and knows its place in the model", "[scene]")
    {
        // A part turned a quarter about +Y, on a node that is itself off the axis.
        Folder const folder;
        folder.add("hull", R"({ "name": "skin", "mesh": 0 },
                              { "name": "arm", "translation": [0, 0, 4], "children": [2] },
                              { "name": "door", "mesh": 0, "translation": [3, 1, 0], "scale": [2, 2, 2],
                                "rotation": [0, 0.70710678, 0, 0.70710678] })", 2, "skin.png");
        ShipPlan plan;
        plan.id        = 1;
        plan.players   = true;
        plan.mass      = 1.0;
        plan.luminance = 500.0f;
        plan.models    = {{.file      = folder.file("hull"),
                           .position  = f64vec3{0.0},
                           .indoors   = false,
                           .collision = ModelSpawn::Collision::None,
                           .on        = nullopt,
                           .node      = {}}};
        plan.glows     = {{.model = 0, .material = "Skin", .marker = {}, .luminance = 700.0f}};

        AssetManager assets;
        Scene        scene;
        scene.add_ship(assets, plan);
        assets.start();
        REQUIRE(load_all(assets));
        REQUIRE(spawn_all(scene, assets));
        CHECK(scene.mistake.empty());
        CHECK(scene.glows == 1);

        // Where the corner at +X of each is, in x and z.
        vector<f32vec2> corners;
        for (auto const [entity, glow] : scene.registry.view<Glow const>().each())
        {
            f32vec4 const corner{1.0f, 0.0f, 0.0f, 1.0f};
            corners.push_back(f32vec2{glm::dot(glow.across_x, corner), glm::dot(glow.across_z, corner)});
            CHECK(glow.luminance == 700.0f);
            CHECK(glow.kelvin == f32vec4{0.0f});
        }
        std::ranges::sort(corners, {}, &f32vec2::x);
        REQUIRE(corners.size() == 2);
        CHECK(glm::distance(corners[0], f32vec2{1.0f, 0.0f}) < 1e-5f);
        CHECK(glm::distance(corners[1], f32vec2{3.0f, 2.0f}) < 1e-5f);

        scene.set_glows(array<f32vec4, 1>{{f32vec4{1.0f, 2.0f, 3.0f, 4.0f}}});
        for (auto const [entity, glow] : scene.registry.view<Glow const>().each())
        {
            CHECK(glow.kelvin == f32vec4{1.0f, 2.0f, 3.0f, 4.0f});
        }

        // A material that nothing has is a mistake.
        scene.begin_game();
        CHECK(scene.glows == 0);
        plan.glows[0].material = "Skni";
        scene.add_ship(assets, plan);
        REQUIRE(load_all(assets));
        REQUIRE(spawn_all(scene, assets));
        CHECK(scene.mistake.contains("Skni"));
    }

    TEST_CASE("what glows at a marker glows there alone", "[scene]")
    {
        Folder const folder;
        folder.add("host", kHost, 3, "skin.png");
        folder.add("seat", kTriangle, 1, "skin.png");

        ShipPlan plan;
        plan.id      = 1;
        plan.players = true;
        plan.mass    = 1.0;
        plan.models  = {{.file      = folder.file("host"),
                         .position  = f64vec3{0.0},
                         .indoors   = false,
                         .collision = ModelSpawn::Collision::None,
                         .on        = nullopt,
                         .node      = {}}};
        plan.glows   = {{.model = 0, .material = "Skin", .marker = "Seat_B", .luminance = 700.0f},
                        {.model = 0, .material = "Skin", .marker = "Seat_A", .luminance = 300.0f}};

        AssetManager assets;
        Scene        scene;
        scene.add_ship(assets, plan);
        assets.start();
        REQUIRE(load_all(assets));
        REQUIRE(spawn_all(scene, assets));
        CHECK(scene.mistake.empty());

        // Neither the host's own part, of the same material, nor the other copy.
        vector<std::tuple<f64, u32, f32>> glowing;
        for (auto const [entity, world, glow] : scene.registry.view<WorldTransform const, Glow const>().each())
        {
            glowing.emplace_back(world.position.x, glow.index, glow.luminance);
        }
        std::ranges::sort(glowing);
        CHECK(glowing == vector<std::tuple<f64, u32, f32>>{{2.0, 1u, 300.0f}, {5.0, 0u, 700.0f}});

        // A node that asks for no model is a mistake, and so is a material that one lacks.
        for (auto const& [marker, material, complaint] : {std::tuple{"part", "Skin", "part"}, std::tuple{"Seat_A", "Skni", "Skni"}})
        {
            scene.begin_game();
            plan.glows = {{.model = 0, .material = material, .marker = marker, .luminance = 1.0f}};
            scene.add_ship(assets, plan);
            REQUIRE(load_all(assets));
            REQUIRE(spawn_all(scene, assets));
            CHECK(scene.mistake.contains(complaint));
        }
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

    TEST_CASE("the pieces of a hull keep their places in line, however the models load", "[scene]")
    {
        Folder const folder;
        folder.add("host", kHost, 3, "skin.png");
        // Each with something drawn, since a model without does not load.
        folder.add("seat", R"({ "name": "part", "mesh": 0 },
                              { "name": "COL_a", "extras": { "physics": "box", "half_extents": [1, 1, 1] } },
                              { "name": "COL_b", "translation": [0.5, 0, 0],
                                "extras": { "physics": "box", "half_extents": [1, 1, 1] } })", 3, "skin.png");
        folder.add("late", R"({ "name": "part", "mesh": 0 },
                              { "name": "COL_c", "translation": [9, 0, 0],
                                "extras": { "physics": "box", "half_extents": [1, 1, 1] } })", 2, "skin.png");

        auto const line = [&](bool together) {
            AssetManager       assets;
            Scene              scene;
            entt::entity const ship = scene.registry.create();
            assets.start();
            auto const spawn = [&](char const* name, u64 order) {
                ModelSpawn model  = spawn_of(assets.load_model(folder.file(name)));
                model.shapes_ship = ship;
                model.order       = order;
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

            vector<std::pair<u64, f64>> pieces;
            for (auto const [entity, world, piece] :
                 scene.registry.view<WorldTransform const, physics::ShipShape const>().each())
            {
                pieces.emplace_back(piece.order, world.position.x);
            }
            std::ranges::sort(pieces);
            CHECK(pieces.size() == 5);
            CHECK(std::ranges::adjacent_find(pieces, {}, &std::pair<u64, f64>::first) == pieces.end());
            return pieces;
        };
        CHECK(line(true) == line(false));
    }
}
