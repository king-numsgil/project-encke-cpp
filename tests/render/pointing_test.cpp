#include "core/pch.hpp"

#include "render/pointing.hpp"

#include "render/components.hpp"
#include "world/transform.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace encke
{
    namespace
    {
        struct Corner
        {
            f32vec3 position;
            f32vec2 uv;
        };

        // A screen 2 wide and 1 high about its own middle, facing +Z.
        constexpr f32 kHalf = 0.5f;

        vector<Corner> corners()
        {
            return {{f32vec3{1.0f, -kHalf, 0.0f}, f32vec2{1.0f, 1.0f}},
                    {f32vec3{-1.0f, kHalf, 0.0f}, f32vec2{0.0f, 0.0f}},
                    {f32vec3{-1.0f, -kHalf, 0.0f}, f32vec2{0.0f, 1.0f}},
                    {f32vec3{1.0f, kHalf, 0.0f}, f32vec2{1.0f, 0.0f}}};
        }

        entt::entity add(entt::registry& registry, u32 index, f64vec3 const& position, f64quat const& rotation)
        {
            entt::entity const entity = registry.create();
            registry.emplace<WorldTransform>(
                entity, WorldTransform{.position = position, .rotation = rotation, .scale = f32vec3{1.0f}});
            registry.emplace<InstrumentScreen>(
                entity, InstrumentScreen{.region = {},
                                         .index  = index,
                                         .lit    = true,
                                         .touch  = screen_quad(span<Corner const>{corners()})});
            return entity;
        }

        bool near(f32vec2 a, f32vec2 b)
        {
            return glm::distance(a, b) < 1e-4f;
        }
    }

    TEST_CASE("a screen's corners are found by its UVs", "[pointing]")
    {
        vector<Corner>             four = corners();
        optional<ScreenQuad> const quad = screen_quad(span<Corner const>{four});
        REQUIRE(quad.has_value());
        CHECK(quad->corner == f32vec3{-1.0f, kHalf, 0.0f});
        CHECK(quad->across == f32vec3{2.0f, 0.0f, 0.0f});
        CHECK(quad->down == f32vec3{0.0f, -1.0f, 0.0f});

        four[1].uv = f32vec2{0.3f, 0.0f};
        CHECK_FALSE(screen_quad(span<Corner const>{four}).has_value());
        four.pop_back();
        CHECK_FALSE(screen_quad(span<Corner const>{four}).has_value());
    }

    TEST_CASE("the middle of the picture is where the camera looks", "[pointing]")
    {
        WorldTransform const camera{
            .position = f64vec3{5.0, 0.0, 0.0}, .rotation = f64quat{1.0, 0.0, 0.0, 0.0}, .scale = f32vec3{1.0f}};
        Camera const lens{.vertical_fov = glm::radians(90.0)};

        Ray const middle = ray_through(camera, lens, f64vec2{0.5}, 2.0);
        CHECK(middle.origin == camera.position);
        CHECK(glm::distance(middle.direction, f64vec3{0.0, 0.0, -1.0}) < 1e-12);

        // The top right corner: up by 1 and right by the aspect.
        Ray const corner = ray_through(camera, lens, f64vec2{1.0, 0.0}, 2.0);
        CHECK(glm::distance(corner.direction, glm::normalize(f64vec3{2.0, 1.0, -1.0})) < 1e-12);
    }

    TEST_CASE("a ray finds the nearest screen it meets the front of", "[pointing]")
    {
        // As far out as the scene is, where an f32 is good to centimetres.
        f64vec3 const  origin{1.0e6, -6.121e6, -7.0e5};
        f64quat const  upright{1.0, 0.0, 0.0, 0.0};
        entt::registry registry;
        entt::entity const close = add(registry, 3, origin + f64vec3{0.0, 0.0, -2.0}, upright);
        add(registry, 4, origin + f64vec3{0.0, 0.0, -5.0}, upright);

        auto const at = [&](f64vec3 const& target) {
            return point_at(registry, Ray{.origin = origin, .direction = glm::normalize(target)});
        };
        optional<Pointed> found = at(f64vec3{0.5, 0.25, -2.0});
        REQUIRE(found.has_value());
        CHECK(found->display == 3);
        CHECK(near(found->at, f32vec2{0.75f, 0.25f}));

        // Past its edge, and behind the eye.
        CHECK_FALSE(at(f64vec3{0.0, 1.0, -2.0}).has_value());
        CHECK_FALSE(at(f64vec3{0.0, 0.0, 1.0}).has_value());

        // Dark, it is not there: the one behind is.
        registry.get<InstrumentScreen>(close).lit = false;
        found = at(f64vec3{0.0, 0.0, -1.0});
        REQUIRE(found.has_value());
        CHECK(found->display == 4);

        // Nor one of another seat, and nothing is touched from its back.
        registry.get<InstrumentScreen>(close).lit = true;
        registry.get<InstrumentScreen>(close).touch.reset();
        CHECK(at(f64vec3{0.0, 0.0, -1.0})->display == 4);
        registry.clear();
        add(registry, 0, origin + f64vec3{0.0, 0.0, -2.0}, glm::angleAxis(3.14159265358979323846, f64vec3{0.0, 1.0, 0.0}));
        CHECK_FALSE(at(f64vec3{0.0, 0.0, -1.0}).has_value());
    }
}
