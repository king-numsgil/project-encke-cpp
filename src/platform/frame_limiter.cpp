#include "core/pch.hpp"

#include "platform/frame_limiter.hpp"

namespace encke
{
    namespace
    {
        // Sub-frame event stamping: the most often the limiter's idle time
        // pumps events, so input is stamped finer than the frame. A ceiling,
        // not a rate: a frame with less idle time pumps less, down to the
        // frame's own poll.
        constexpr f64 kIdlePumpHz = 120.0;
    }

    void FrameLimiter::idle_until(Clock::time_point deadline, Clock::time_point frame_start)
    {
        // SDL_DelayNS, not std::this_thread::sleep_for: on Windows SDL waits
        // on a high-resolution timer, where MinGW's sleep_for goes through
        // Sleep() and the default 15.6 ms tick.
        auto const sleep = [](Clock::duration span) {
            auto const ns = std::chrono::duration_cast<std::chrono::nanoseconds>(span).count();
            if (ns > 0)
            {
                SDL_DelayNS(static_cast<u64>(ns));
            }
        };

        auto const pump_period = std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<f64>(1.0 / kIdlePumpHz));

        // Pumps fall on a grid from the frame's start, the deadline it woke
        // at and polled, so they hold their rate rather than drifting by
        // each wake's lateness. A slot the frame's work overran is pumped
        // as soon as the work ends; a slot at or past the deadline is left
        // to the next frame's poll, which pumps first.
        Clock::time_point next_pump = frame_start + pump_period;
        Clock::time_point now       = Clock::now();
        while (next_pump < deadline)
        {
            sleep(next_pump - now);
            SDL_PumpEvents();

            now = Clock::now();
            while (next_pump <= now)
            {
                next_pump += pump_period;
            }
        }
        sleep(deadline - now);
    }

    f64 FrameLimiter::wait(bool enabled)
    {
        if (!enabled)
        {
            next_frame_.reset();
            return 0.0;
        }

        auto const period = std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<f64>(1.0 / kHz));
        auto const start  = Clock::now();

        if (next_frame_.has_value() && start < *next_frame_)
        {
            idle_until(*next_frame_, *next_frame_ - period);
        }

        auto const woke = Clock::now();

        // Deadlines advance by whole periods, so oversleeping one frame is
        // made up by the next and the average holds the rate. A frame that
        // ran more than a period late restarts the schedule from now rather
        // than racing to catch up.
        if (!next_frame_.has_value() || woke - *next_frame_ > period)
        {
            next_frame_ = woke + period;
        }
        else
        {
            *next_frame_ += period;
        }

        return std::chrono::duration<f64, std::milli>(woke - start).count();
    }
}
