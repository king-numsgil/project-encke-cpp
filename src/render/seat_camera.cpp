#include "core/pch.hpp"

#include "render/seat_camera.hpp"

#include <algorithm>

namespace encke
{
    namespace
    {
        // As the walk camera's, so sitting down does not change the feel.
        constexpr f64 kLookRadiansPerPixel = 0.0025;
        constexpr f64 kPitchLimit          = 1.55;

        // The view dome runs from 15 degrees below level to 45 above.
        constexpr f64 kDomeMiddle = 15.0 * 3.14159265358979323846 / 180.0;
    }

    void SeatCamera::begin(Transform const& eye)
    {
        eye_   = eye;
        yaw_   = 0.0;
        pitch_ = kDomeMiddle;
    }

    void SeatCamera::look(f32vec2 const& pixels)
    {
        yaw_ -= static_cast<f64>(pixels.x) * kLookRadiansPerPixel;
        pitch_ = std::clamp(pitch_ - static_cast<f64>(pixels.y) * kLookRadiansPerPixel, -kPitchLimit, kPitchLimit);
    }

    void SeatCamera::place(Transform& camera) const
    {
        camera.parent   = eye_.parent;
        camera.position = eye_.position;
        camera.rotation = glm::normalize(eye_.rotation * glm::angleAxis(yaw_, f64vec3{0.0, 1.0, 0.0}) *
                                         glm::angleAxis(pitch_, f64vec3{1.0, 0.0, 0.0}));
    }
}
