#include "core/pch.hpp"

#include "scenario/scenario.hpp"

#include <catch2/catch_test_macros.hpp>

namespace encke::scenario
{
    TEST_CASE("a scenario reads settings and every kind of step", "[scenario]")
    {
        string const text = R"({
            "name": "tour",
            "settings": { "ui": false, "stats": false, "tonemap": "agx", "ev100": 13.5, "windows": ["normals"] },
            "steps": [
                // Comments are allowed: the files are written by hand.
                { "op": "settle" },
                { "op": "settle", "min_frames": 3 },
                { "op": "capture", "file": "pole.png" },
                { "op": "freeze_terrain" },
                { "op": "camera", "position": [1, 2, 3], "target": [4, 5, 6] },
                { "op": "fly", "velocity": [0, 0, -200], "frames": 120 },
                { "op": "wait", "frames": 4 },
                { "op": "set", "taa": false, "shading": "brute_force", "wireframe": "only", "octree": true },
                { "op": "thaw_terrain" },
                { "op": "interactive" }
            ]
        })";

        optional<Scenario> const scenario = parse(text, "test");
        REQUIRE(scenario.has_value());

        CHECK(scenario->name == "tour");
        CHECK(scenario->settings.ui == false);
        CHECK(scenario->settings.stats == false);
        CHECK(scenario->settings.tonemap == Tonemap::AgX);
        CHECK(scenario->settings.ev100 == 13.5f);
        CHECK(scenario->settings.windows == vector<DebugWindow>{DebugWindow::Normals});
        CHECK_FALSE(scenario->settings.taa.has_value());

        REQUIRE(scenario->steps.size() == 10);
        CHECK(std::get<Settle>(scenario->steps[0]).min_frames == Settle{}.min_frames);
        CHECK(std::get<Settle>(scenario->steps[1]).min_frames == 3);
        CHECK(std::get<Capture>(scenario->steps[2]).file == "pole.png");
        CHECK(std::holds_alternative<FreezeTerrain>(scenario->steps[3]));

        Camera const& camera = std::get<Camera>(scenario->steps[4]);
        CHECK(camera.position == array<f64, 3>{{1.0, 2.0, 3.0}});
        CHECK(camera.up == array<f64, 3>{{0.0, 1.0, 0.0}});

        CHECK(std::get<Fly>(scenario->steps[5]).frames == 120);
        CHECK(std::get<Wait>(scenario->steps[6]).frames == 4);

        Settings const& set = std::get<Settings>(scenario->steps[7]);
        CHECK(set.taa == false);
        CHECK(set.shading == DebugView::BruteForce);
        CHECK(set.wireframe == Wireframe::Only);
        CHECK(set.octree == true);
        CHECK_FALSE(set.collision.has_value());

        CHECK(op_name(scenario->steps[8]) == "thaw_terrain");
        CHECK(std::holds_alternative<Interactive>(scenario->steps[9]));
    }

    TEST_CASE("a spawn step reads its grid and shape", "[scenario]")
    {
        optional<Scenario> const scenario = parse(R"({ "steps": [
            { "op": "spawn", "shape": "sphere", "position": [0, 6, 0], "count": [4, 2, 3], "tilt": 20 },
            { "op": "spawn" }
        ] })", "test");
        REQUIRE(scenario.has_value());

        Spawn const& spheres = std::get<Spawn>(scenario->steps[0]);
        CHECK(spheres.shape == Shape::Sphere);
        CHECK(spheres.count == array<u32, 3>{{4, 2, 3}});
        CHECK(spheres.tilt == 20.0);
        CHECK(spheres.size == Spawn{}.size);

        CHECK(std::get<Spawn>(scenario->steps[1]).shape == Shape::Box);
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "spawn", "shape": "cone" }] })", "test"));
    }

    TEST_CASE("a model step reads its file and place", "[scenario]")
    {
        optional<Scenario> const scenario = parse(R"({ "steps": [
            { "op": "model", "file": "models/a.gltf", "position": [1, 2, 3], "indoors": true },
            { "op": "model", "file": "models/b.gltf" }
        ] })", "test");
        REQUIRE(scenario.has_value());

        PlaceModel const& placed = std::get<PlaceModel>(scenario->steps[0]);
        CHECK(placed.file == "models/a.gltf");
        CHECK(placed.position == array<f64, 3>{{1.0, 2.0, 3.0}});
        CHECK(placed.indoors);
        CHECK(op_name(scenario->steps[0]) == "model");
        CHECK_FALSE(std::get<PlaceModel>(scenario->steps[1]).indoors);

        CHECK_FALSE(parse(R"({ "steps": [{ "op": "model" }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "model", "file": "/models/a.gltf" }] })", "test"));
    }

    TEST_CASE("a light step reads its lamp, and refuses one that cannot shine", "[scenario]")
    {
        optional<Scenario> const scenario = parse(R"({ "steps": [
            { "op": "light", "position": [0, 3, 0], "target": [0, 0, 0], "colour": [1, 0.5, 0],
              "intensity": 500, "angle": 30, "radius": 8 },
            { "op": "light", "position": [0, 3, 0] }
        ] })", "test");
        REQUIRE(scenario.has_value());

        PlaceLight const& lamp = std::get<PlaceLight>(scenario->steps[0]);
        CHECK(lamp.position == array<f64, 3>{{0.0, 3.0, 0.0}});
        CHECK(lamp.colour == array<f32, 3>{{1.0f, 0.5f, 0.0f}});
        CHECK(lamp.intensity == 500.0f);
        CHECK(lamp.angle == 30.0);
        CHECK(lamp.radius == 8.0f);
        CHECK(op_name(scenario->steps[0]) == "light");
        CHECK(std::get<PlaceLight>(scenario->steps[1]).angle == PlaceLight{}.angle);

        CHECK_FALSE(parse(R"({ "steps": [{ "op": "light" }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "light", "position": [0, 3, 0], "angle": 90 }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "light", "position": [0, 3, 0], "radius": 0 }] })", "test"));
    }

    TEST_CASE("a walk step reads its input, and movement is a setting", "[scenario]")
    {
        optional<Scenario> const scenario = parse(R"({
            "settings": { "movement": "walk" },
            "steps": [
                { "op": "walk", "move": [0, 1], "frames": 90, "sprint": true },
                { "op": "walk", "jump": true, "frames": 1 },
                { "op": "set", "movement": "jetpack" }
            ]
        })", "test");
        REQUIRE(scenario.has_value());

        CHECK(scenario->settings.movement == Movement::Walk);

        Walk const& forward = std::get<Walk>(scenario->steps[0]);
        CHECK(forward.move == array<f64, 2>{{0.0, 1.0}});
        CHECK(forward.frames == 90);
        CHECK(forward.sprint);
        CHECK_FALSE(forward.jump);

        Walk const& jump = std::get<Walk>(scenario->steps[1]);
        CHECK(jump.jump);
        CHECK(jump.move == array<f64, 2>{{0.0, 0.0}});

        CHECK(std::get<Settings>(scenario->steps[2]).movement == Movement::Jetpack);
        CHECK_FALSE(parse(R"({ "settings": { "movement": "fly" } })", "test"));
    }

    TEST_CASE("the scene is a startup setting, and the seat a movement", "[scenario]")
    {
        optional<Scenario> const scenario =
            parse(R"({ "settings": { "scene": "space", "movement": "seat" },
                       "steps": [{ "op": "set", "orbits": true, "helm": true }] })", "test");
        REQUIRE(scenario.has_value());
        CHECK(std::get<Settings>(scenario->steps[0]).helm == true);
        CHECK_FALSE(scenario->settings.orbits.has_value());
        CHECK(std::get<Settings>(scenario->steps[0]).orbits == true);
        CHECK(scenario->settings.scene == SceneKind::Space);
        CHECK(scenario->settings.movement == Movement::Seat);

        CHECK_FALSE(parse(R"({ "steps": [{ "op": "set", "scene": "field" }] })", "test"));
        CHECK_FALSE(parse(R"({ "settings": { "scene": "moon" } })", "test"));
    }

    TEST_CASE("an action step reads its action, value and frames", "[scenario]")
    {
        optional<Scenario> const scenario = parse(R"({ "steps": [
            { "op": "action", "action": "toggle_jetpack" },
            { "op": "action", "action": "fly_move", "value": [0, 0, 1], "frames": 30 },
            { "op": "action", "action": "zoom", "hold": true }
        ] })", "test");
        REQUIRE(scenario.has_value());

        Action const& press = std::get<Action>(scenario->steps[0]);
        CHECK(press.action == "toggle_jetpack");
        CHECK(press.value == vector<f32>{1.0f});
        CHECK(press.frames == 1);

        Action const& fly = std::get<Action>(scenario->steps[1]);
        CHECK(fly.value == vector<f32>{0.0f, 0.0f, 1.0f});
        CHECK(fly.frames == 30);
        CHECK(op_name(scenario->steps[1]) == "action");
        CHECK_FALSE(fly.hold);
        CHECK(std::get<Action>(scenario->steps[2]).hold);

        CHECK_FALSE(parse(R"({ "steps": [{ "op": "action" }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "action", "action": "a", "value": [] }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "action", "action": "a", "value": [1, 2, 3, 4] }] })", "test"));
    }

    TEST_CASE("a page step reads its display and page", "[scenario]")
    {
        optional<Scenario> const scenario =
            parse(R"({ "steps": [{ "op": "page", "display": "copilot_mfd_left", "page": "base:drive" }] })", "test");
        REQUIRE(scenario.has_value());
        CHECK(std::get<ShowPage>(scenario->steps[0]).display == "copilot_mfd_left");
        CHECK(std::get<ShowPage>(scenario->steps[0]).page == "base:drive");
        CHECK(op_name(scenario->steps[0]) == "page");

        CHECK_FALSE(parse(R"({ "steps": [{ "op": "page", "display": "copilot_mfd_left" }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "page", "page": "base:drive" }] })", "test"));
    }

    TEST_CASE("knob and look steps read what they turn, and to where", "[scenario]")
    {
        optional<Scenario> const scenario = parse(R"({ "steps": [
            { "op": "knob", "knob": "battery", "to": "ON" },
            { "op": "look", "left": 40.5, "up": -52 }
        ] })", "test");
        REQUIRE(scenario.has_value());
        CHECK(std::get<TurnKnob>(scenario->steps[0]).knob == "battery");
        CHECK(std::get<TurnKnob>(scenario->steps[0]).to == "ON");
        CHECK(op_name(scenario->steps[0]) == "knob");
        CHECK(std::get<Look>(scenario->steps[1]).left == 40.5);
        CHECK(std::get<Look>(scenario->steps[1]).up == -52.0);
        CHECK(op_name(scenario->steps[1]) == "look");

        CHECK_FALSE(parse(R"({ "steps": [{ "op": "knob", "knob": "battery" }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "knob", "to": "ON" }] })", "test"));
    }

    TEST_CASE("save and load steps take nothing", "[scenario]")
    {
        optional<Scenario> const scenario = parse(R"({ "steps": [{ "op": "save" }, { "op": "load" }] })", "test");
        REQUIRE(scenario.has_value());
        CHECK(std::holds_alternative<SaveGame>(scenario->steps[0]));
        CHECK(std::holds_alternative<LoadGame>(scenario->steps[1]));
        CHECK(op_name(scenario->steps[1]) == "load");
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "save", "file": "x" }] })", "test"));
    }

    TEST_CASE("a scenario with a mistake in it is refused", "[scenario]")
    {
        // An unknown op, a misspelt field, a bad enum name, a path out of the
        // output folder, and a startup setting in a set step.
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "teleport" }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "wait", "frame": 3 }] })", "test"));
        CHECK_FALSE(parse(R"({ "settings": { "tonemap": "filmic" } })", "test"));
        CHECK_FALSE(parse(R"({ "settings": { "wireframe": "on" } })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "capture", "file": "/tmp/x.png" }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "set", "srgb_ui": true }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "set", "collision_lod": 0 }] })", "test"));
        CHECK(parse(R"({ "settings": { "collision_lod": 0 } })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "set", "game": "field" }] })", "test"));
        CHECK_FALSE(parse(R"({ "steps": [{ "op": "set", "mods": "game" }] })", "test"));
        CHECK(parse(R"({ "settings": { "mods": "game" } })", "test"));

        optional<Scenario> const other = parse(R"({ "settings": { "game": "field_vera_rubin" } })", "test");
        REQUIRE(other);
        CHECK(other->settings.game == "field_vera_rubin");
    }

    TEST_CASE("a step written out reads back as the same step", "[scenario]")
    {
        Step const step = Camera{.position = {{-2.55, 1.33, -1.62}}, .target = {{-3.0, 1.17, -2.0}}};
        string const json = to_json(step);
        CHECK(json.starts_with(R"({"op":"camera")"));

        optional<Scenario> const scenario = parse(R"({ "steps": [)" + json + "] }", "test");
        REQUIRE(scenario.has_value());
        REQUIRE(scenario->steps.size() == 1);
        CHECK(std::get<Camera>(scenario->steps[0]).position == std::get<Camera>(step).position);
    }
}
