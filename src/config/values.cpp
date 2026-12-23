#include "core/pch.hpp"

#include "config/physics.hpp"
#include "config/render.hpp"
#include "config/terrain.hpp"

// The tuning values themselves.
namespace encke::config
{
    Render const& render()
    {
        static constexpr Render kRender{
            .clusters           = {.near = 0.1f, .far = 400.0f},
            .sensor             = {.range = 12.0, .luminance = 1000.0f},
            .cabin_ambient      = {{1000.0f, 950.0f, 875.0f}},
            .instruments        = {.luminance = 1500.0f, .heading_min_speed = 0.05},
            .seat               = {.zoom_fov_degrees = 30.0, .zoom_seconds = 0.15},
            .max_anisotropy     = 16.0f,
            .sun_angular_radius = 0.004653,
            .shadows            = {.distance      = 150.0f,
                                   .split_lambda  = 0.75f,
                                   .fade_fraction = 0.1f,
                                   .caster_margin = 200.0,
                                   .spot_near     = 0.05,
                                   .bias_constant = -2.0f,
                                   .bias_slope    = -2.5f,
                                   .normal_offset = 1.5f},
            .taa                = {.jitter_count = 16, .sharpness = 0.5f},
            .exposure           = {.automatic       = true,
                                   .log_min         = -8.0f,
                                   .log_range       = 30.0f,
                                   .low_percentile  = 0.10f,
                                   .high_percentile = 0.95f,
                                   .min_ev          = -2.0f,
                                   .max_ev          = 18.0f,
                                   .compensation    = 0.0f,
                                   .speed_brighter  = 3.0f,
                                   .speed_darker    = 1.0f},
        };
        return kRender;
    }

    Terrain const& terrain()
    {
        static constexpr Terrain kTerrain{
            .finest_lod          = 0,
            .split_factor        = 2.0,
            .cull_factor         = 2.0,
            .surface_map_lod     = 16,
            .impostor_hysteresis = 1.25,
        };
        return kTerrain;
    }

    Physics const& physics()
    {
        static constexpr Physics kPhysics{
            .step_hz               = 60.0,
            .max_steps             = 4,
            .collision_lod         = 1,
            .collision_margin      = 8.0,
            .collision_keep_steps  = 300,
            .ship_space_hysteresis = 0.3,
            .character             = {.height            = 1.8,
                                      .radius            = 0.3,
                                      .eye_height        = 1.7,
                                      .walk_speed        = 4.5,
                                      .sprint_speed      = 9.0,
                                      .jump_speed        = 4.9,
                                      .ground_response   = 12.0,
                                      .air_response      = 1.0,
                                      .stop_speed        = 1.0e-3,
                                      .max_slope_degrees = 50.0,
                                      .step_up           = 0.4,
                                      .step_down         = 0.5,
                                      .mass              = 80.0},
            .flight                = {.drive_g             = 3.0,
                                      .boost_g             = 6.0,
                                      .rcs_station_newtons = 32'000.0,
                                      .wet_mass            = 270'000.0,
                                      .half_turn_seconds   = 20.0,
                                      .max_speed           = 100'000.0},
        };
        return kPhysics;
    }
}
