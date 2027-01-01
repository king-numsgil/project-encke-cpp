#include "core/pch.hpp"

#include "ui/instruments/dome_hud.hpp"

#include "ui/instruments/style.hpp"
#include "ui/paint/painter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace encke::instruments
{
    namespace
    {
        // The dome's overlay being drawn: angles on it to texels.
        struct Canvas
        {
            paint::Painter&   painter;
            Region const&     region;
            ViewScreen const& dome;

            // Texels to a degree, the same across as up.
            f32 scale() const
            {
                return static_cast<f32>(region.height) /
                       static_cast<f32>(glm::degrees(dome.elevation_high - dome.elevation_low));
            }

            f32vec2 at(f64vec2 const& angles) const
            {
                f64 const u = 0.5 * (1.0 + angles.x / dome.azimuth);
                f64 const v = (dome.elevation_high - angles.y) / (dome.elevation_high - dome.elevation_low);
                return f32vec2{static_cast<f32>(region.x) + static_cast<f32>(u) * static_cast<f32>(region.width),
                               static_cast<f32>(region.y) + static_cast<f32>(v) * static_cast<f32>(region.height)};
            }

            // Text of the dome's size about `middle`.
            void text(f32vec2 const& middle, u32 colour, char const* text) const
            {
                f32 const     height = style::kDomeText * scale();
                f32vec2 const size{painter.text_width(height, text), height};
                painter.text(middle - 0.5f * size, height, colour, text);
            }
        };

        // The edge of a rectangle, its line half to either side.
        void frame(Canvas const& canvas, f32vec2 const& from, f32vec2 const& to, u32 colour)
        {
            f32 const line = style::kDomeLine * canvas.scale();
            canvas.painter.outline(from - 0.5f * line, to + 0.5f * line, line, colour);
        }

        // A value in its frame, `wide` texts to either side of `middle`.
        void boxed_text(Canvas const& canvas, f32vec2 const& middle, f32 wide, char const* text)
        {
            f32 const     height = style::kDomeText * canvas.scale();
            f32vec2 const half{wide * height, 0.65f * height};
            canvas.painter.box(middle - half, middle + half, style::kBoxBack);
            frame(canvas, middle - half, middle + half, style::kText);
            canvas.text(middle, style::kText, text);
        }

        // The image's columns are meridians, which close in further up: what
        // `draw` draws about `middle`, at `elevation`, is widened to look as
        // drawn.
        template<typename Draw>
        void unsqueezed(Canvas const& canvas, f32vec2 const& middle, f64 elevation, Draw const& draw)
        {
            canvas.painter.stretched(middle.x, static_cast<f32>(1.0 / std::cos(elevation)), draw);
        }

        // A tape sliding past its middle, where `value`, degrees, is boxed:
        // across with its numbers above, or upright with them to the right.
        // `label` writes a number, or nothing for one the tape does not have.
        template<typename Label>
        void tape(Canvas const& canvas, f32vec2 const& middle, bool upright, f64 value, char const* boxed,
                  Label const& label)
        {
            f32 const  scale = canvas.scale();
            f32 const  line  = style::kDomeLine * scale;
            auto const place = [&](f32 along, f32 off) {
                return upright ? f32vec2{middle.x + off, middle.y - along} : f32vec2{middle.x + along, middle.y - off};
            };

            f64 const first = std::ceil((value - style::kTapeReach) / style::kTapeMinor) * style::kTapeMinor;
            for (f64 mark = first; mark <= value + style::kTapeReach; mark += style::kTapeMinor)
            {
                char number[8]{};
                if (!label(mark, number))
                {
                    continue;
                }
                bool const major = std::abs(std::remainder(mark, style::kTapeMajor)) < 1e-6;
                f32 const  along = static_cast<f32>(mark - value) * scale;
                f32 const  tick  = (major ? style::kTapeMajorTick : style::kTapeMinorTick) * scale;
                canvas.painter.line(place(along, 0.0f), place(along, tick), line, style::kDim);
                if (major)
                {
                    f32 const off = tick + (upright ? 1.3f : 0.7f) * style::kDomeText * scale;
                    canvas.text(place(along, off), style::kDim, number);
                }
            }

            // The value itself, on the other side of the ticks.
            boxed_text(canvas, place(0.0f, -(upright ? 2.4f : 1.2f) * style::kDomeText * scale), 2.0f, boxed);
            canvas.painter.line(place(0.0f, 0.0f), place(0.0f, -0.4f * style::kDomeText * scale), 2.0f * line,
                                style::kText);
        }

        // Both tapes, degrees: `held` is the number in the box.
        void heading_tape(Canvas const& canvas, f64 heading, f64 held)
        {
            f64 const     elevation = glm::radians(style::kHeadingTapeElevation);
            f32vec2 const middle    = canvas.at(f64vec2{0.0, elevation});

            // Rounded first, so that it never reads 360.0.
            char boxed[16];
            std::snprintf(boxed, sizeof(boxed), "%05.1f", std::fmod(std::round(held * 10.0) / 10.0, 360.0));
            unsqueezed(canvas, middle, elevation, [&] {
                tape(canvas, middle, false, heading, boxed, [](f64 mark, char (&out)[8]) {
                    int const degrees = (static_cast<int>(std::lround(mark)) % 360 + 360) % 360;
                    std::snprintf(out, sizeof(out), "%03d", degrees);
                    return true;
                });
            });
        }

        void elevation_tape(Canvas const& canvas, f64 elevation, f64 held)
        {
            f32vec2 const middle =
                canvas.at(f64vec2{glm::radians(style::kSideAzimuth), glm::radians(style::kSideElevation)});
            char boxed[16];
            std::snprintf(boxed, sizeof(boxed), "%+05.1f", held);
            tape(canvas, middle, true, elevation, boxed, [](f64 mark, char (&out)[8]) {
                int const degrees = static_cast<int>(std::lround(mark));
                std::snprintf(out, sizeof(out), degrees == 0 ? "%d" : "%+d", degrees);
                return std::abs(mark) < 90.0 + 1e-6;
            });
        }

        // The lever as a bar, filled from its middle: up for the main drive,
        // down for the RCS astern. The percentage is below it.
        void throttle_bar(Canvas const& canvas, f32vec2 const& middle, f64 throttle, f64 held, bool boost)
        {
            f32 const scale = canvas.scale();
            f32 const line  = style::kDomeLine * scale;
            f32 const half  = style::kThrottleHalf * scale;
            f32 const reach = style::kThrottleReach * scale;
            f32 const level = middle.y - static_cast<f32>(throttle) * reach;
            u32 const fill  = boost || throttle < 0.0 ? style::kWarning : style::kGood;

            canvas.painter.box(f32vec2{middle.x - half, std::min(level, middle.y)},
                               f32vec2{middle.x + half, std::max(level, middle.y)}, fill);
            frame(canvas, middle - f32vec2{half, reach}, middle + f32vec2{half, reach}, style::kDim);
            canvas.painter.line(middle - f32vec2{2.0f * half, 0.0f}, middle + f32vec2{2.0f * half, 0.0f}, line,
                                style::kText);

            char percent[16];
            std::snprintf(percent, sizeof(percent), "%.0f%%", held * 100.0);
            f32 const off = reach + style::kDomeText * scale;
            canvas.text(f32vec2{middle.x, middle.y - off}, boost ? style::kWarning : style::kDim,
                        boost ? "BOOST" : "THR");
            canvas.text(f32vec2{middle.x, middle.y + off}, style::kText, percent);
        }

        void throttle_and_speed(Canvas const& canvas, Readings const& readings)
        {
            f32vec2 const middle =
                canvas.at(f64vec2{-glm::radians(style::kSideAzimuth), glm::radians(style::kSideElevation)});
            throttle_bar(canvas, middle, readings.live.throttle, readings.held.throttle, readings.live.boost);

            // Inside of the bar, its unit beneath.
            f64 const     held = readings.held.speed;
            bool const    far  = held >= style::kSpeedInKilometres;
            f32 const     text = style::kDomeText * canvas.scale();
            f32vec2 const at{middle.x + 4.2f * text, middle.y};
            char          speed[24];
            std::snprintf(speed, sizeof(speed), far ? "%.3f" : "%.1f", far ? held / 1000.0 : held);
            boxed_text(canvas, at, 2.4f, speed);
            canvas.text(f32vec2{at.x, at.y + 1.3f * text}, style::kDim, far ? "km/s" : "m/s");
        }

        // The arrow, and inside of it how far there is to turn.
        void marker_arrow(Canvas const& canvas, f64vec3 const& marker, u32 colour)
        {
            optional<EdgeArrow> const arrow =
                edge_arrow(marker, canvas.dome, glm::radians(style::kArrowMargin), glm::radians(style::kArrowAstern));
            if (!arrow.has_value())
            {
                return;
            }

            f32 const     scale = canvas.scale();
            f32vec2 const at    = canvas.at(arrow->at);
            f32vec2 const way{static_cast<f32>(arrow->toward.x), -static_cast<f32>(arrow->toward.y)};

            char angle[16];
            std::snprintf(angle, sizeof(angle), "%.0f", glm::degrees(arrow->angle));
            unsqueezed(canvas, at, arrow->at.y, [&] {
                canvas.painter.arrow(at, at + way * (style::kArrowLength * scale), style::kArrowHalf * scale, colour);
                canvas.text(at - way * (1.3f * style::kDomeText * scale), colour, angle);
            });
        }
    }

    void dome_hud(paint::Painter& painter, Region const& region, Readings const& readings)
    {
        FlightData const& data = readings.live;
        if (!data.dome.has_value())
        {
            return;
        }
        Canvas const canvas{.painter = painter, .region = region, .dome = *data.dome};

        painter.clip(region);
        heading_tape(canvas, glm::degrees(data.bow.heading), glm::degrees(readings.held.bow.heading));
        elevation_tape(canvas, glm::degrees(data.bow.elevation), glm::degrees(readings.held.bow.elevation));
        throttle_and_speed(canvas, readings);
        if (data.prograde.has_value())
        {
            marker_arrow(canvas, *data.prograde, style::kPrograde);
            marker_arrow(canvas, -*data.prograde, style::kRetrograde);
        }
    }
}
