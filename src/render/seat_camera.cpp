#include "core/pch.hpp"

#include "render/seat_camera.hpp"

#include "config/render.hpp"

#include <algorithm>
#include <cmath>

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
        zoom_  = 0.0;
    }

    void SeatCamera::look(f32vec2 const& pixels)
    {
        f64 const slower  = std::tan(0.5 * field_of_view()) / std::tan(0.5 * Camera{}.vertical_fov);
        f64 const radians = kLookRadiansPerPixel * slower;
        yaw_ -= static_cast<f64>(pixels.x) * radians;
        pitch_ = std::clamp(pitch_ - static_cast<f64>(pixels.y) * radians, -kPitchLimit, kPitchLimit);
    }

    void SeatCamera::face(f64 left, f64 up)
    {
        yaw_   = left;
        pitch_ = std::clamp(up, -kPitchLimit, kPitchLimit);
    }

    void SeatCamera::zoom(bool in, f64 seconds)
    {
        f64 const step = seconds / config::render().seat.zoom_seconds;
        zoom_          = std::clamp(zoom_ + (in ? step : -step), 0.0, 1.0);
    }

    f64 SeatCamera::field_of_view() const
    {
        return glm::mix(Camera{}.vertical_fov, config::render().seat.zoom_fov(), glm::smoothstep(0.0, 1.0, zoom_));
    }

    void SeatCamera::place(Transform& camera, Camera& lens) const
    {
        camera.parent   = eye_.parent;
        camera.position = eye_.position;
        camera.rotation = glm::normalize(eye_.rotation * glm::angleAxis(yaw_, f64vec3{0.0, 1.0, 0.0}) *
                                         glm::angleAxis(pitch_, f64vec3{1.0, 0.0, 0.0}));
        lens.vertical_fov = field_of_view();
    }
}
