#include "core/pch.hpp"

#include "terrain/ground_probe.hpp"

#include <algorithm>

namespace encke::terrain
{
    GroundProbe::GroundProbe(BodyTerrain const& terrain, u32 lod)
        : sampler_(terrain)
        , voxel_size_(terrain.voxel_size(lod))
        , octaves_(octaves_for_voxel(sampler_.octaves(), terrain.voxel_size(lod)))
    {
    }

    optional<f64vec3> GroundProbe::hit(f64vec3 const& from, f64vec3 const& direction, f64 reach) const
    {
        auto const value = [&](f64 t) {
            return static_cast<f64>(sampler_.sample_value(from + direction * t, voxel_size_, octaves_));
        };

        f64 t = 0.0;
        f64 v = value(t);
        if (v <= 0.0)
        {
            return from;
        }

        // Steps of half the value are safe while the field's gradient stays
        // under 2, the cull factor's assumption too; a floor keeps the march
        // from crawling as it closes in.
        f64 const least = voxel_size_ * 0.05;
        while (t < reach)
        {
            f64 const next = t + std::max(0.5 * v, least);
            f64 const at   = value(next);
            if (at <= 0.0)
            {
                // Bracketed: bisect to well under a millimetre.
                f64 low  = t;
                f64 high = next;
                for (int step = 0; step < 40; ++step)
                {
                    f64 const middle = 0.5 * (low + high);
                    (value(middle) > 0.0 ? low : high) = middle;
                }
                return from + direction * high;
            }
            t = next;
            v = at;
        }
        return nullopt;
    }

    optional<f64vec3> GroundProbe::below(f64vec3 const& from) const
    {
        return hit(from, -glm::normalize(from));
    }
}
