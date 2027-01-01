#include "core/pch.hpp"

#include "ui/instruments/page_painter.hpp"

#include "ui/paint/painter.hpp"
#include "vulkan/bindless.hpp"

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
            array<f32, 8> const numbers{{command.x0, command.y0, command.x1, command.y1, command.size,
                                         command.from, command.to, command.radius}};
            return std::ranges::all_of(numbers, [](f32 number) { return std::isfinite(number); });
        }

        // The texels of `region` between two of its places, to the nearest.
        Region part_of(Region const& region, f32vec2 const& from, f32vec2 const& to)
        {
            auto const inside = [](f32 at, u32 first, u32 size) {
                return static_cast<u32>(
                    std::clamp(std::round(at), static_cast<f32>(first), static_cast<f32>(first + size)));
            };
            u32 const left   = inside(from.x, region.x, region.width);
            u32 const top    = inside(from.y, region.y, region.height);
            u32 const right  = inside(to.x, region.x, region.width);
            u32 const bottom = inside(to.y, region.y, region.height);
            return Region{left, top, std::max(right, left) - left, std::max(bottom, top) - top};
        }

        void paint_text(paint::Painter& painter, f32vec2 at, f32 height, DrawCommand const& command, string_view text)
        {
            u32 const font = static_cast<u32>(std::max(command.font, 0));
            if (command.align != TextAlign::Left)
            {
                f32 const width = painter.text_width(height, text, font);
                at.x -= command.align == TextAlign::Right ? width : 0.5f * width;
            }
            painter.text(at, height, command.colour, text, font);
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

    void paint_page(paint::Painter& painter, Region const& region, mods::wire::DisplayFrame const& display,
                    span<u32 const> images)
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
            f32 const     size   = command.size * scale;
            f32 const     radius = command.radius * scale;
            switch (command.kind)
            {
            case DrawKind::Line:
                painter.line(from, to, size, command.colour);
                break;

            case DrawKind::Rectangle:
                if (command.colour == command.colour_to)
                {
                    painter.box(from, to, command.colour, radius);
                }
                else
                {
                    painter.gradient(from, to, command.colour, command.colour_to, command.from, radius);
                }
                break;

            case DrawKind::Outline:
                painter.outline(from, to, size, command.colour, radius);
                break;

            case DrawKind::Image:
            {
                size_t const image = static_cast<size_t>(std::max(command.image, 0));
                if (image < images.size() && images[image] != BindlessSet::kInvalid)
                {
                    painter.image(from, to, images[image], command.colour, radius);
                }
                break;
            }

            case DrawKind::Clip:
                painter.clip(part_of(region, from, to));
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
