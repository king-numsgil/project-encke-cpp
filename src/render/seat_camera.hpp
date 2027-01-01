#pragma once

#include "render/camera.hpp"
#include "world/transform.hpp"

namespace encke
{
    // First-person look from a seat: the head stays at the eye point and
    // turns in the seat's own frame, so it holds still in the ship whatever
    // the ship does. Yaw is about the seat's up; pitch stops short of
    // straight up and down. It zooms, to read the displays.
    class SeatCamera
    {
    public:
        // Sits down at `eye`: where the eyes are in the ship its parent
        // names, -Z the way the seat faces. Looks at the middle of the view
        // dome, not zoomed.
        void begin(Transform const& eye);

        // The seat moved, and the eyes with it. The head stays as it is turned.
        void move(Transform const& eye) { eye_ = eye; }

        // Turns the head by `look`, mouse pixels, +x right, +y down: less the
        // further it is zoomed, so that what is looked at moves as fast.
        void look(f32vec2 const& pixels);

        // Turns the head to `left` and `up` of straight ahead, radians.
        void face(f64 left, f64 up);

        // Moves toward zoomed in or out for `seconds`, taking
        // render.json's seat.zoom_seconds from one to the other.
        void zoom(bool in, f64 seconds);

        // The camera at the eye, a child of the ship, and its field of view.
        void place(Transform& camera, Camera& lens) const;

    private:
        f64 field_of_view() const;

        Transform eye_;
        f64       yaw_   = 0.0;
        f64       pitch_ = 0.0;
        f64       zoom_  = 0.0;   // 0 out, 1 in
    };
}
