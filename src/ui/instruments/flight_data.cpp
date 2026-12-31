#include "core/pch.hpp"

#include "ui/instruments/flight_data.hpp"

#include "physics/gravity.hpp"
#include "physics/ship_flight.hpp"
#include "config/render.hpp"
#include "render/scene.hpp"
#include "ui/instruments/style.hpp"
#include "world/bodies.hpp"

#include <algorithm>

namespace encke::instruments
{
    void Readings::take(FlightData const& data, f64 seconds)
    {
        live = data;
        since_ += seconds;
        // A hair early, or rounding makes it a frame late.
        if (since_ > style::kNumberSeconds - 1e-6 && !(held == live))
        {
            held   = live;
            since_ = 0.0;
        }
    }

    optional<FlightData> gather(Scene const& scene)
    {
        constexpr f64 kGravity = 9.80665;

        entt::registry const& registry = scene.registry;
        if (!registry.valid(scene.ship) || !registry.valid(scene.sensor))
        {
            return nullopt;
        }
        auto const* const flight = registry.try_get<physics::ShipFlight>(scene.ship);
        auto const* const ship   = registry.try_get<WorldTransform>(scene.ship);
        auto const* const sensor = registry.try_get<WorldTransform>(scene.sensor);
        if (flight == nullptr || ship == nullptr || sensor == nullptr)
        {
            return nullopt;
        }

        Surroundings const around = surroundings_at(registry, ship->position).value_or(Surroundings{});
        f64 const          speed  = glm::length(flight->velocity);

        // Bodies stand still, so a velocity in the world is one about them.
        optional<physics::Attractor> const body = physics::attractor_at(registry, ship->position);
        Atmosphere const* const air = body.has_value() ? registry.try_get<Atmosphere>(body->entity) : nullptr;

        // Every dome shows the same directions, so any of them will do.
        auto const           domes = registry.view<ViewScreen const>();
        optional<ViewScreen> dome;
        if (domes.begin() != domes.end())
        {
            dome = domes.get<ViewScreen const>(*domes.begin());
        }

        return FlightData{
            .altitude = around.altitude,
            .speed    = speed,
            .vertical = glm::dot(flight->velocity, around.up),
            .throttle = flight->throttle,
            .boost    = flight->boost,
            .engines  = glm::length(flight->acceleration) / kGravity,
            .rates    = glm::degrees(flight->spin),
            .assist   = flight->assist,
            .place       = body.has_value() ? ship->position - body->centre : f64vec3{0.0},
            .velocity    = body.has_value() ? flight->velocity : f64vec3{0.0},
            .body_radius = body.has_value() ? body->radius : 0.0,
            .body_air    = air != nullptr ? air->height : 0.0,
            .body_pull   = body.has_value() ? body->surface_gravity * body->radius * body->radius : 0.0,
            .bow      = star_angles(sensor->rotation * f64vec3{0.0, 0.0, 1.0}),
            .prograde = speed > config::render().instruments.heading_min_speed
                            ? optional<f64vec3>{glm::conjugate(sensor->rotation) * (flight->velocity / speed)}
                            : nullopt,
            .dome     = dome,
        };
    }
}
