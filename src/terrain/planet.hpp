#pragma once

#include <memory>

namespace encke::terrain
{
    struct BodyTerrain;

    // On a body's entity: its terrain, meshed about the entity's origin,
    // which is therefore the body's centre, in the entity's frame. Radius,
    // seed and graph set are the BodyTerrain's.
    struct PlanetTerrain
    {
        std::shared_ptr<BodyTerrain const> terrain;
    };
}
