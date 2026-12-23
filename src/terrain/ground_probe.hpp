#pragma once

#include "terrain/terrain_field.hpp"

namespace encke::terrain
{
    // The field's own surface below a point, found by marching and bisecting
    // the point query at one LOD: what a chunk at that LOD meshes there, to
    // the voxel's few centimetres of Surface Nets error. For standing things
    // on the ground. Body-relative, like everything in BodyTerrain. One per
    // thread.
    class GroundProbe
    {
    public:
        GroundProbe(BodyTerrain const& terrain, u32 lod);

        // The first crossing along the ray from `from` along `direction`
        // (unit) within `reach` metres; nullopt if there is none. From
        // inside, `from` itself.
        optional<f64vec3> hit(f64vec3 const& from, f64vec3 const& direction, f64 reach = 100'000.0) const;

        // hit() toward the body's centre.
        optional<f64vec3> below(f64vec3 const& from) const;

    private:
        mutable TerrainSampler sampler_;
        f64                    voxel_size_ = 0.0;
        u32                    octaves_    = 0;
    };
}
