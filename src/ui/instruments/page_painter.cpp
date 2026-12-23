#include "core/pch.hpp"

#include "ui/instruments/page_painter.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace encke::instruments
{
    namespace
    {
        using mods::wire::DrawCommand;
        using mods::wire::DrawKind;
        using mods::wire::TextAlign;

        // ImGui's angles are from +x, clockwise with y down; the wire's from
        // straight up.
        f32 imgui_angle(f32 degrees)
        {
            return glm::radians(degrees - 90.0f);
        }

        bool finite(DrawCommand const& command)
        {
            array<f32, 7> const numbers{{command.x0, command.y0, command.x1, command.y1, command.size,
                                         command.from, command.to}};
            return std::ranges::all_of(numbers, [](f32 number) { return std::isfinite(number); });
        }

        void paint_text(ImDrawList& list, ImVec2 at, f32 scale, DrawCommand const& command, char const* text)
        {
            // As a font of that height, for CalcTextSize, which rounds a
            // width up to a whole texel.
            char const* const end = text + command.text_length;
            ImGui::PushFont(nullptr, command.size * scale);
            if (command.align != TextAlign::Left)
            {
                f32 const width = ImGui::CalcTextSize(text, end).x;
                at.x -= command.align == TextAlign::Right ? width : 0.5f * width;
            }
            list.AddText(ImGui::GetFont(), ImGui::GetFontSize(), at, command.colour, text, end);
            ImGui::PopFont();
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

    void paint_page(ImDrawList& list, Region const& region, mods::wire::DisplayFrame const& display)
    {
        f32 const    scale = display_scale(region);
        ImVec2 const origin{static_cast<f32>(region.x), static_cast<f32>(region.y)};
        auto const   place = [&](f32 x, f32 y) { return ImVec2{origin.x + x * scale, origin.y + y * scale}; };

        for (DrawCommand const& command : commands_of(display))
        {
            if (!finite(command))
            {
                continue;
            }
            ImVec2 const from = place(command.x0, command.y0);
            f32 const    size = command.size * scale;
            switch (command.kind)
            {
            case DrawKind::Line:
                // Not AddLine, which moves both ends by half a texel.
                list.PathLineTo(from);
                list.PathLineTo(place(command.x1, command.y1));
                list.PathStroke(command.colour, size);
                break;

            case DrawKind::Rectangle:
                list.AddRectFilled(from, place(command.x1, command.y1), command.colour);
                break;

            case DrawKind::Outline:
            {
                // A stroke lies half to either side of its path.
                ImVec2 const to   = place(command.x1, command.y1);
                f32 const    half = 0.5f * size;
                list.PathRect(ImVec2{from.x + half, from.y + half}, ImVec2{to.x - half, to.y - half});
                list.PathStroke(command.colour, size, ImDrawFlags_Closed);
                break;
            }

            case DrawKind::Arc:
            {
                // Once round is all there is; more would only cost segments.
                f32 const to = command.from + std::clamp(command.to - command.from, -360.0f, 360.0f);
                list.PathArcTo(from, std::max(command.x1, 0.0f) * scale, imgui_angle(command.from), imgui_angle(to));
                list.PathStroke(command.colour, size);
                break;
            }

            case DrawKind::Text:
                paint_text(list, from, scale, command, display.text + command.text_start);
                break;
            }
        }
    }
}
