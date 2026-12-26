#include "core/pch.hpp"

#include "render/shadows.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace encke
{
    namespace
    {
        using config::kCascadeCount;
        using config::kFirstShipView;
        using config::kPlanetShadowView;

        entt::entity entity(u32 id)
        {
            return entt::entity{id};
        }

        RenderObject ball(f64vec3 const& centre, f64 radius, entt::entity ship = entt::null)
        {
            RenderObject object;
            object.bounds_centre = centre;
            object.bounds_radius = radius;
            object.ship          = ship;
            return object;
        }

        // The camera at the middle, the Sun overhead, and a ship `offset` away
        // made of two balls along her +Y, the turn applied.
        RenderList scene_with(span<entt::entity const> ships, span<f64vec3 const> places, f64quat const& turn)
        {
            RenderList list;
            list.star = Starlight{.direction = f64vec3{0.0, 1.0, 0.0}, .illuminance = 1.0, .colour = f32vec3{1.0f}};
            for (size_t index = 0; index < ships.size(); ++index)
            {
                list.ships.push_back({.entity = ships[index], .position = places[index], .rotation = turn});
                for (f64 const along : {0.0, 30.0})
                {
                    list.objects.push_back(
                        ball(places[index] + turn * f64vec3{0.0, along, 0.0}, 5.0, ships[index]));
                }
            }
            return list;
        }

        f64quat const kUpright{1.0, 0.0, 0.0, 0.0};
    }

    TEST_CASE("the nearest ships have a map of the sun's to themselves", "[shadows]")
    {
        array<entt::entity, 3> const ships{{entity(1), entity(2), entity(3)}};
        array<f64vec3, 3> const      places{{f64vec3{0.0, 0.0, -900.0}, f64vec3{0.0, 0.0, -100.0},
                                             f64vec3{0.0, 0.0, -400.0}}};

        RenderList list = scene_with(ships, places, kUpright);
        list.objects.push_back(ball(f64vec3{0.0, 0.0, -20.0}, 1.0));   // no ship's
        list.objects.push_back(ball(places[1], 1.0, ships[1]));
        list.objects.back().indoors = true;

        ShadowPlan plan;
        plan_shadows(list, 1.0, plan);
        REQUIRE(plan.ship_count == 2);
        CHECK(plan.ships[0] == ships[1]);
        CHECK(plan.ships[1] == ships[2]);

        // Each ship in her own map and in no cascade; the one left over, and
        // what is no ship's, in the cascades. What is indoors is in neither.
        RenderObject const& near  = list.objects[2];
        RenderObject const& left  = list.objects[0];
        RenderObject const& other = list.objects[6];
        RenderObject const& cabin = list.objects[7];
        f64vec3 const       eye   = list.camera.position;
        CHECK(plan.holds(kFirstShipView, near, eye));
        CHECK_FALSE(plan.holds(kFirstShipView + 1, near, eye));
        CHECK_FALSE(plan.holds(0, near, eye));
        CHECK(plan.holds(0, left, eye));
        CHECK_FALSE(plan.holds(kFirstShipView, left, eye));
        CHECK(plan.holds(0, other, eye));
        CHECK_FALSE(plan.holds(kFirstShipView, other, eye));
        CHECK_FALSE(plan.holds(0, cabin, eye));
        CHECK_FALSE(plan.holds(kFirstShipView, cabin, eye));

        // No planet lights them.
        CHECK_FALSE(plan.holds(kPlanetShadowView, near, eye));
    }

    TEST_CASE("a ship's map keeps its size as she turns, and stays on her", "[shadows]")
    {
        array<entt::entity, 1> const ships{{entity(1)}};
        array<f64vec3, 1> const      places{{f64vec3{1e6, 2e5, -7e5}}};

        optional<f64> extent;
        for (f64 const angle : {0.0, 0.4, 1.3, 2.9})
        {
            f64quat const turn = glm::angleAxis(angle, glm::normalize(f64vec3{1.0, 0.3, -0.5}));
            RenderList    list = scene_with(ships, places, turn);
            list.camera.position = places[0] + f64vec3{0.0, 0.0, 60.0};

            ShadowPlan plan;
            plan_shadows(list, 1.0, plan);
            REQUIRE(plan.ship_count == 1);
            ShadowMapView const& map = plan.views[kFirstShipView];
            CHECK(std::abs(map.extent - extent.value_or(map.extent)) < 1e-6);
            extent = map.extent;

            // Everything of her is inside the box.
            for (RenderObject const& object : list.objects)
            {
                f64vec3 const at{map.light_view * f64vec4{object.bounds_centre, 1.0}};
                CHECK(std::abs(at.x) + object.bounds_radius <= map.extent);
                CHECK(std::abs(at.y) + object.bounds_radius <= map.extent);
                CHECK(at.z + object.bounds_radius <= 0.0);
                CHECK(at.z - object.bounds_radius >= -map.depth);
            }
        }
    }

    TEST_CASE("the sun's maps are empty in a planet's shadow", "[shadows]")
    {
        constexpr f64 kRadius = 6'371'000.0;
        constexpr f64 kAway   = kRadius + 400'000.0;

        array<entt::entity, 1> const ships{{entity(1)}};
        array<f64vec3, 1> const      places{{f64vec3{0.0, 0.0, -50.0}}};
        RenderList                   list = scene_with(ships, places, kUpright);
        f64vec3 const                eye  = list.camera.position;

        // The Sun is up +Y. `angle` round from under it, seen from the Earth.
        auto const held = [&](f64 angle, bool air) {
            list.atmosphere.reset();
            if (air)
            {
                AtmosphereView earth;
                earth.centre    = f64vec3{-std::sin(angle), -std::cos(angle), 0.0} * kAway;
                earth.radius    = kRadius;
                list.atmosphere = earth;
            }
            ShadowPlan plan;
            plan_shadows(list, 1.0, plan);
            CHECK(plan.ship_count == 1);
            return plan.holds(kFirstShipView, list.objects[0], eye);
        };

        // 400 km up, the ground hides the Sun from 110 degrees on.
        CHECK(held(0.0, true));
        CHECK(held(1.7, true));
        CHECK(held(1.9, true));
        CHECK_FALSE(held(1.95, true));
        CHECK_FALSE(held(3.1, true));

        // Without air the lighting pass knows of no planet: it is in the maps.
        CHECK(held(3.1, false));
    }

    TEST_CASE("a planet casts on a ship from the sun's side of her only", "[shadows]")
    {
        array<entt::entity, 1> const ships{{entity(1)}};
        array<f64vec3, 1> const      places{{f64vec3{0.0, 0.0, -50.0}}};
        RenderList const             list = scene_with(ships, places, kUpright);

        ShadowPlan plan;
        plan_shadows(list, 1.0, plan);

        // The Sun is up +Y. An Earth 400 km below or beside, and one over her.
        constexpr f64 kRadius = 6'371'000.0;
        constexpr f64 kAway   = kRadius + 400'000.0;
        for (u32 cascade = 0; cascade < kCascadeCount; ++cascade)
        {
            ShadowMapView const& map = plan.views[cascade];
            CHECK_FALSE(map.may_cast(f64vec3{0.0, -kAway, 0.0}, kRadius));
            CHECK_FALSE(map.may_cast(f64vec3{kAway * 0.766, -kAway * 0.643, 0.0}, kRadius));
            CHECK_FALSE(map.may_cast(f64vec3{kAway, 0.0, 0.0}, kRadius));
            CHECK(map.may_cast(f64vec3{0.0, kAway, 0.0}, kRadius));
            CHECK(map.may_cast(f64vec3{kAway * 0.766, kAway * 0.643, 0.0}, kRadius));
        }
    }
}
