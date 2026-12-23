#pragma once

#include <chrono>

namespace encke
{
    // The CPU frame limiter: present mode stays MAILBOX, and the loop sleeps
    // here to hold kHz.
    class FrameLimiter
    {
    public:
        static constexpr f64 kHz = 60.0;

        // Sleeps until the next frame's deadline if `enabled`; returns the
        // milliseconds slept. Disabled, it forgets the schedule.
        f64 wait(bool enabled);

        // Forgets the schedule, for a gap that was not a frame.
        void reset() { next_frame_.reset(); }

    private:
        using Clock = std::chrono::steady_clock;

        // Sub-frame event stamping. The limiter's sleep: until `deadline`,
        // pumping events on a grid from `frame_start`. Pumping only queues
        // events, stamped with the time; Window::poll still takes them at the
        // top of the frame. Uncapped, or when the frame's work leaves no idle
        // slot, nothing pumps here and input is stamped once a frame.
        static void idle_until(Clock::time_point deadline, Clock::time_point frame_start);

        // The deadline the next frame may start at.
        optional<Clock::time_point> next_frame_;
    };
}
