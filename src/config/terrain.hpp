#pragma once

// assets/config/terrain.json, which says what each value is for. Its keys are
// these names. No defaults here: a key the file lacks is an error.
namespace encke::config
{
    struct Terrain
    {
        u32 finest_lod;
        f64 split_factor;
        f64 cull_factor;
        u32 surface_map_lod;
        f64 impostor_hysteresis;
    };

    // The file's values, fixed for the run. Only after config::load().
    Terrain const& terrain();
}
