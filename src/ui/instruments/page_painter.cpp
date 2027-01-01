#include "core/pch.hpp"

#include "ui/instruments/page_painter.hpp"

#include "ui/paint/painter.hpp"

#include <algorithm>
#include <cmath>

namespace encke::instruments
{
    namespace
    {
        using mods::wire::DrawCommand;
        using mods::wire::DrawKind;
        using mods::wire::TextAlign;

        bool finite(DrawCommand const& command)
        {
            array<f32, 7> const numbers{{command.x0, command.y0, command.x1, command.y1, command.size,
                                         command.from, command.to}};
            return std::ranges::all_of(numbers, [](f32 number) { return std::isfinite(number); });
        }

        void paint_text(paint::Painter& painter, f32vec2 at, f32 height, DrawCommand const& command, string_view text)
        {
            if (command.align != TextAlign::Left)
            {
                f32 const width = painter.text_width(height, text);
                at.x -= command.align == TextAlign::Right ? width : 0.5f * width;
            }
            painter.text(at, height, command.colour, text);
        }
    }

    f32 display_scale(Region const& region)
    {
        return static_cast<f32>(region.height) / kDisplayUnits;
    }

    span<DrawCommand const> commands_of(mods::wire::DisplayFrame const& display)
    {
        return {display.commands, static_cast<size_t>(std::max(display.command_count, 0))};
    }

    void paint_page(paint::Painter& painter, Region const& region, mods::wire::DisplayFrame const& display)
    {
        f32 const     scale = display_scale(region);
        f32vec2 const origin{static_cast<f32>(region.x), static_cast<f32>(region.y)};
        auto const    place = [&](f32 x, f32 y) { return origin + f32vec2{x, y} * scale; };

        painter.clip(region);
        painter.box(origin, origin + f32vec2{static_cast<f32>(region.width), static_cast<f32>(region.height)},
                    display.back);
        for (DrawCommand const& command : commands_of(display))
        {
            if (!finite(command))
            {
                continue;
            }
            f32vec2 const from = place(command.x0, command.y0);
            f32vec2 const to   = place(command.x1, command.y1);
            f32 const     size = command.size * scale;
            switch (command.kind)
            {
            case DrawKind::Line:
                painter.line(from, to, size, command.colour);
                break;

            case DrawKind::Rectangle:
                painter.box(from, to, command.colour);
                break;

            case DrawKind::Outline:
                painter.outline(from, to, size, command.colour);
                break;

            case DrawKind::Arc:
                painter.arc(from, std::max(command.x1, 0.0f) * scale, command.from, command.to, size, command.colour);
                break;

            case DrawKind::Text:
                paint_text(painter, from, size, command,
                           string_view{display.text + command.text_start, static_cast<size_t>(command.text_length)});
                break;
            }
        }
    }
}
