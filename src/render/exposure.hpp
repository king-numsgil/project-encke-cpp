#pragma once

#include <cmath>

namespace encke
{
    // 1 / (1.2 * 2^EV100): the saturation-based exposure for a camera set
    // to that EV at ISO 100.
    inline f32 exposure_from_ev100(f32 ev100)
    {
        return 1.0f / (1.2f * std::exp2(ev100));
    }
}
