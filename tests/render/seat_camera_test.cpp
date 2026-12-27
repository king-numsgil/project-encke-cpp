#include "core/pch.hpp"

#include "config/render.hpp"
#include "render/seat_camera.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace encke
{
    TEST_CASE("the seat zooms in and out, and turns slower zoomed", "[camera]")
    {
        SeatCamera seat;
        Transform  camera;
        Camera     lens;
        seat.begin(Transform{.position = f64vec3{1.0, 2.0, 3.0}});

        // How far a look of 100 pixels right turns the view.
        auto const turned = [&] {
            seat.place(camera, lens);
            f64quat const before = camera.rotation;
            seat.look(f32vec2{100.0f, 0.0f});
            seat.place(camera, lens);
            f64vec3 const ahead{0.0, 0.0, -1.0};
            return glm::length(camera.rotation * ahead - before * ahead);
        };
        f64 const wide = turned();
        CHECK(camera.position == f64vec3{1.0, 2.0, 3.0});
        CHECK(lens.vertical_fov == Camera{}.vertical_fov);

        seat.zoom(true, 0.5 * config::render().seat.zoom_seconds);
        seat.place(camera, lens);
        CHECK(lens.vertical_fov < Camera{}.vertical_fov);
        CHECK(lens.vertical_fov > config::render().seat.zoom_fov());
        seat.zoom(true, 10.0);
        CHECK(turned() < 0.5 * wide);
        CHECK(std::abs(lens.vertical_fov - config::render().seat.zoom_fov()) < 1e-12);

        seat.zoom(false, 10.0);
        seat.place(camera, lens);
        CHECK(std::abs(lens.vertical_fov - Camera{}.vertical_fov) < 1e-12);

        // Faced a quarter turn left, whatever it looked at before.
        seat.face(glm::radians(90.0), 0.0);
        seat.place(camera, lens);
        CHECK(glm::distance(camera.rotation * f64vec3{0.0, 0.0, -1.0}, f64vec3{-1.0, 0.0, 0.0}) < 1e-12);
    }
}
