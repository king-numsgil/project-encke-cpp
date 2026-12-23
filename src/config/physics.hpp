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
            f64 drive_g;
            f64 boost_g;
            f64 rcs_station_newtons;
            f64 wet_mass;
            f64 half_turn_seconds;
            f64 max_speed;

            // Accelerations, m/s^2 and rad/s^2, and the turn's peak rate, rad/s.
            f64 drive_acceleration() const { return drive_g * 9.80665; }
            f64 boost_acceleration() const { return boost_g * 9.80665; }
            f64 rcs_acceleration() const { return 2.0 * rcs_station_newtons / wet_mass; }
            f64 turn_acceleration() const
            {
                return 4.0 * 3.14159265358979323846 / (half_turn_seconds * half_turn_seconds);
            }
            f64 turn_rate() const { return turn_acceleration() * (0.5 * half_turn_seconds); }
        };

        f64       step_hz;
        u32       max_steps;
        u32       collision_lod;
        f64       collision_margin;
        u64       collision_keep_steps;
        f64       ship_space_hysteresis;
        Character character;
        Flight    flight;
    };

    // The file's values, fixed for the run. Only after config::load().
    Physics const& physics();
}
