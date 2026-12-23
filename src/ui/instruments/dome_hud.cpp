#include "core/pch.hpp"

#include "ui/instruments/dome_hud.hpp"

#include "ui/instruments/style.hpp"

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
            ImDrawList&       list;
            Region const&     region;
            ViewScreen const& dome;

            // Texels to a degree, the same across as up.
            f32 scale() const
            {
                return static_cast<f32>(region.height) /
                       static_cast<f32>(glm::degrees(dome.elevation_high - dome.elevation_low));
            }

            ImVec2 at(f64vec2 const& angles) const
            {
                f64 const u = 0.5 * (1.0 + angles.x / dome.azimuth);
                f64 const v = (dome.elevation_high - angles.y) / (dome.elevation_high - dome.elevation_low);
                return ImVec2{static_cast<f32>(region.x) + static_cast<f32>(u) * static_cast<f32>(region.width),
                              static_cast<f32>(region.y) + static_cast<f32>(v) * static_cast<f32>(region.height)};
            }

            // Text of the dome's size about `middle`.
            void text(ImVec2 middle, ImU32 colour, char const* text) const
            {
                f32 const    height = style::kDomeText * scale();
                ImVec2 const size   = ImGui::GetFont()->CalcTextSizeA(height, FLT_MAX, 0.0f, text);
                list.AddText(ImGui::GetFont(), height, ImVec2{middle.x - 0.5f * size.x, middle.y - 0.5f * size.y},
                             colour, text);
            }
        };

        // A value in its frame, `wide` texts to either side of `middle`.
        void boxed_text(Canvas const& canvas, ImVec2 middle, f32 wide, char const* text)
        {
            f32 const    height = style::kDomeText * canvas.scale();
            ImVec2 const half{wide * height, 0.65f * height};
            ImVec2 const from{middle.x - half.x, middle.y - half.y};
            ImVec2 const to{middle.x + half.x, middle.y + half.y};
            canvas.list.AddRectFilled(from, to, style::kBoxBack);
            canvas.list.AddRect(from, to, style::kText, 0.0f, style::kDomeLine * canvas.scale());
            canvas.text(middle, style::kText, text);
        }

        // The image's columns are meridians, which close in further up: what
        // `draw` draws about `middle`, at `elevation`, is widened to look as
        // drawn.
        template<typename Draw>
        void unsqueezed(Canvas const& canvas, ImVec2 middle, f64 elevation, Draw const& draw)
        {
            int const first = canvas.list.VtxBuffer.Size;
            draw();
            f32 const widen = static_cast<f32>(1.0 / std::cos(elevation));
            for (int index = first; index < canvas.list.VtxBuffer.Size; ++index)
            {
                f32& x = canvas.list.VtxBuffer[index].pos.x;
                x      = middle.x + (x - middle.x) * widen;
            }
        }

        // A tape sliding past its middle, where `value`, degrees, is boxed:
        // across with its numbers above, or upright with them to the right.
        // `label` writes a number, or nothing for one the tape does not have.
        template<typename Label>
        void tape(Canvas const& canvas, ImVec2 middle, bool upright, f64 value, char const* boxed, Label const& label)
        {
            f32 const  scale = canvas.scale();
            f32 const  line  = style::kDomeLine * scale;
            auto const place = [&](f32 along, f32 off) {
                return upright ? ImVec2{middle.x + off, middle.y - along} : ImVec2{middle.x + along, middle.y - off};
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
                canvas.list.AddLine(place(along, 0.0f), place(along, tick), style::kDim, line);
                if (major)
                {
                    f32 const off = tick + (upright ? 1.3f : 0.7f) * style::kDomeText * scale;
                    canvas.text(place(along, off), style::kDim, number);
                }
            }

            // The value itself, on the other side of the ticks.
            boxed_text(canvas, place(0.0f, -(upright ? 2.4f : 1.2f) * style::kDomeText * scale), 2.0f, boxed);
            canvas.list.AddLine(place(0.0f, 0.0f), place(0.0f, -0.4f * style::kDomeText * scale), style::kText,
                                2.0f * line);
        }

        // Both tapes, degrees: `held` is the number in the box.
        void heading_tape(Canvas const& canvas, f64 heading, f64 held)
        {
            f64 const    elevation = glm::radians(style::kHeadingTapeElevation);
            ImVec2 const middle    = canvas.at(f64vec2{0.0, elevation});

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
            ImVec2 const middle =
                canvas.at(f64vec2{glm::radians(style::kSideAzimuth), glm::radians(style::kSideElevation)});
            char         boxed[16];
            std::snprintf(boxed, sizeof(boxed), "%+05.1f", held);
            tape(canvas, middle, true, elevation, boxed, [](f64 mark, char (&out)[8]) {
                int const degrees = static_cast<int>(std::lround(mark));
                std::snprintf(out, sizeof(out), degrees == 0 ? "%d" : "%+d", degrees);
                return std::abs(mark) < 90.0 + 1e-6;
            });
        }

        // The lever as a bar, filled from its middle: up for the main drive,
        // down for the RCS astern. The percentage is below it.
        void throttle_bar(Canvas const& canvas, ImVec2 middle, f64 throttle, f64 held, bool boost)
        {
            f32 const   scale = canvas.scale();
            f32 const   line  = style::kDomeLine * scale;
            f32 const   half  = style::kThrottleHalf * scale;
            f32 const   reach = style::kThrottleReach * scale;
            f32 const   level = middle.y - static_cast<f32>(throttle) * reach;
            ImU32 const fill  = boost || throttle < 0.0 ? style::kWarning : style::kGood;

            canvas.list.AddRectFilled(ImVec2{middle.x - half, std::min(level, middle.y)},
                                      ImVec2{middle.x + half, std::max(level, middle.y)}, fill);
            canvas.list.AddRect(ImVec2{middle.x - half, middle.y - reach}, ImVec2{middle.x + half, middle.y + reach},
                                style::kDim, 0.0f, line);
            canvas.list.AddLine(ImVec2{middle.x - 2.0f * half, middle.y}, ImVec2{middle.x + 2.0f * half, middle.y},
                                style::kText, line);

            char percent[16];
            std::snprintf(percent, sizeof(percent), "%.0f%%", held * 100.0);
            f32 const off = reach + style::kDomeText * scale;
            canvas.text(ImVec2{middle.x, middle.y - off}, boost ? style::kWarning : style::kDim, boost ? "BOOST" : "THR");
            canvas.text(ImVec2{middle.x, middle.y + off}, style::kText, percent);
        }

        void throttle_and_speed(Canvas const& canvas, Readings const& readings)
        {
            ImVec2 const middle =
                canvas.at(f64vec2{-glm::radians(style::kSideAzimuth), glm::radians(style::kSideElevation)});
            throttle_bar(canvas, middle, readings.live.throttle, readings.held.throttle, readings.live.boost);

            // Inside of the bar, its unit beneath.
            f64 const    held = readings.held.speed;
            bool const   far  = held >= style::kSpeedInKilometres;
            f32 const    text = style::kDomeText * canvas.scale();
            ImVec2 const at{middle.x + 4.2f * text, middle.y};
            char         speed[24];
            std::snprintf(speed, sizeof(speed), far ? "%.3f" : "%.1f", far ? held / 1000.0 : held);
            boxed_text(canvas, at, 2.4f, speed);
            canvas.text(ImVec2{at.x, at.y + 1.3f * text}, style::kDim, far ? "km/s" : "m/s");
        }

        // The arrow, and inside of it how far there is to turn.
        void marker_arrow(Canvas const& canvas, f64vec3 const& marker, ImU32 colour)
        {
            optional<EdgeArrow> const arrow =
                edge_arrow(marker, canvas.dome, glm::radians(style::kArrowMargin), glm::radians(style::kArrowAstern));
            if (!arrow.has_value())
            {
                return;
            }

            f32 const    scale = canvas.scale();
            ImVec2 const at    = canvas.at(arrow->at);
            ImVec2 const way{static_cast<f32>(arrow->toward.x), -static_cast<f32>(arrow->toward.y)};
            auto const   point = [&](f32 ahead, f32 aside) {
                return ImVec2{at.x + (way.x * ahead - way.y * aside) * scale,
                              at.y + (way.y * ahead + way.x * aside) * scale};
            };

            char angle[16];
            std::snprintf(angle, sizeof(angle), "%.0f", glm::degrees(arrow->angle));
            unsqueezed(canvas, at, arrow->at.y, [&] {
                canvas.list.AddTriangleFilled(point(style::kArrowLength, 0.0f), point(0.0f, -style::kArrowHalf),
                                              point(0.0f, style::kArrowHalf), colour);
                canvas.text(point(-1.3f * style::kDomeText, 0.0f), colour, angle);
            });
        }
    }

    f32 dome_text_height(Region const& region, ViewScreen const& dome)
    {
        return style::kDomeText * static_cast<f32>(region.height) /
               static_cast<f32>(glm::degrees(dome.elevation_high - dome.elevation_low));
    }

    void dome_hud(ImDrawList& list, Region const& region, Readings const& readings)
    {
        FlightData const& data = readings.live;
        if (!data.dome.has_value())
        {
            return;
        }
        Canvas const canvas{.list = list, .region = region, .dome = *data.dome};

        ImVec2 const from{static_cast<f32>(region.x), static_cast<f32>(region.y)};
        list.PushClipRect(from, ImVec2{from.x + static_cast<f32>(region.width),
                                       from.y + static_cast<f32>(region.height)});
        heading_tape(canvas, glm::degrees(data.bow.heading), glm::degrees(readings.held.bow.heading));
        elevation_tape(canvas, glm::degrees(data.bow.elevation), glm::degrees(readings.held.bow.elevation));
        throttle_and_speed(canvas, readings);
        if (data.prograde.has_value())
        {
            marker_arrow(canvas, *data.prograde, style::kPrograde);
            marker_arrow(canvas, -*data.prograde, style::kRetrograde);
        }
        list.PopClipRect();
    }
}
