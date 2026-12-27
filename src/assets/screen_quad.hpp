#pragma once

namespace encke
{
    // A flat rectangular screen, by its UVs, in its mesh's own space: where
    // u and v are 0, and from there along the whole of u, to the reader's right,
    // and of v, down.
    struct ScreenQuad
    {
        f32vec3 corner{0.0f};
        f32vec3 across{0.0f};
        f32vec3 down{0.0f};
    };

    // Of a mesh of four vertices with the UVs of a unit square's corners;
    // nullopt for any other. `Vertex` has a `position` and a `uv`.
    template<typename Vertex>
    optional<ScreenQuad> screen_quad(span<Vertex const> vertices)
    {
        if (vertices.size() != 4)
        {
            return nullopt;
        }
        auto const at = [&](f32vec2 uv) -> optional<f32vec3> {
            for (Vertex const& vertex : vertices)
            {
                if (glm::distance(vertex.uv, uv) < 0.01f)
                {
                    return vertex.position;
                }
            }
            return nullopt;
        };
        optional<f32vec3> const corner = at(f32vec2{0.0f, 0.0f});
        optional<f32vec3> const right  = at(f32vec2{1.0f, 0.0f});
        optional<f32vec3> const below  = at(f32vec2{0.0f, 1.0f});
        if (!corner.has_value() || !right.has_value() || !below.has_value())
        {
            return nullopt;
        }
        return ScreenQuad{.corner = *corner, .across = *right - *corner, .down = *below - *corner};
    }
}
