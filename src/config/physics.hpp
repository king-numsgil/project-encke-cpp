#pragma once

// assets/config/physics.json, which says what each value is for. Its keys are
// these names. No defaults here: a key the file lacks is an error.
namespace encke::config
{
    struct Physics
    {
        struct Character
        {
            f64 height;
            f64 radius;
            f64 eye_height;
            f64 walk_speed;
            f64 sprint_speed;
            f64 jump_speed;
            f64 ground_response;
            f64 air_response;
            f64 stop_speed;
            f64 max_slope_degrees;
            f64 step_up;
            f64 step_down;
            f64 mass;
        };

        struct Flight
        {
            f64 max_speed;
        };

        struct Cube
        {
            f64 size;
            f64 hysteresis;
        };

        f64       step_hz;
        u32       max_steps;
        u32       collision_lod;
        f64       collision_margin;
        u64       collision_keep_steps;
        f64       ship_space_hysteresis;
        Character character;
        Flight    flight;
        Cube      cube;
    };

    // The file's values, fixed for the run. Only after config::load().
    Physics const& physics();
}
