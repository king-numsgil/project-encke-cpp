#pragma once

// assets/config/render.json, which says what each value is for. Its keys are
// these names. No defaults here: a key the file lacks is an error.
namespace encke::config
{
    struct Render
    {
        struct Clusters
        {
            f32 near;
            f32 far;
        };

        struct Sensor
        {
            f64 range;
            f32 luminance;
        };

        struct Instruments
        {
            f32 luminance;
            f64 heading_min_speed;
        };

        struct Seat
        {
            f64 zoom_fov_degrees;
            f64 zoom_seconds;

            // Radians.
            f64 zoom_fov() const { return zoom_fov_degrees * 3.14159265358979323846 / 180.0; }
        };

        struct Shadows
        {
            f32 distance;
            f32 split_lambda;
            f32 fade_fraction;
            f64 caster_margin;
            f64 ship_distance;
            f64 spot_near;
            f32 bias_constant;
            f32 bias_slope;
            f32 normal_offset;
        };

        struct Planetshine
        {
            f64 fade_low;
            f64 fade_high;
            f64 shadow_distance;
            f64 shadow_blur;
            f64 shadow_reach;
        };

        struct Stars
        {
            f32 brightness;
            f32 density;
            f32 radius;
        };

        struct Taa
        {
            u32 jitter_count;
            f32 sharpness;
        };

        struct Exposure
        {
            bool automatic;
            f32  log_min;
            f32  log_range;
            f32  low_percentile;
            f32  high_percentile;
            f32  min_ev;
            f32  max_ev;
            f32  compensation;
            f32  speed_brighter;
            f32  speed_darker;
        };

        Clusters      clusters;
        Sensor        sensor;
        array<f32, 3> cabin_ambient;
        Instruments   instruments;
        Seat          seat;
        f32           max_anisotropy;
        f64           sun_angular_radius;
        Shadows       shadows;
        Planetshine   planetshine;
        Stars         stars;
        Taa          taa;
        Exposure      exposure;
    };

    // The file's values, fixed for the run. Only after config::load().
    Render const& render();
}
