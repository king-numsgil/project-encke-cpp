#pragma once

#include "world/transform.hpp"

namespace encke
{
    // First-person look from a seat: the head stays at the eye point and
    // turns in the seat's own frame, so it holds still in the ship whatever
    // the ship does. Yaw is about the seat's up; pitch stops short of
    // straight up and down.
    class SeatCamera
    {
    public:
        // Sits down at `eye`: where the eyes are in the ship its parent
        // names, -Z the way the seat faces. Looks at the middle of the view
        // dome.
        void begin(Transform const& eye);

        // Turns the head by `look`, mouse pixels, +x right, +y down.
        void look(f32vec2 const& pixels);

        // The camera at the eye, a child of the ship.
        void place(Transform& camera) const;

    private:
        Transform eye_;
        f64       yaw_   = 0.0;
        f64       pitch_ = 0.0;
    };
}
