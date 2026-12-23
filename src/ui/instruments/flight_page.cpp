#include "core/pch.hpp"

#include "ui/instruments/pages.hpp"
#include "ui/instruments/style.hpp"

#include <cstdio>

namespace encke::instruments
{
    namespace
    {
        void put(ImVec2 at, f32 height, ImU32 colour, char const* text)
        {
            ImGui::PushFont(nullptr, height);
            ImGui::SetCursorPos(at);
            ImGui::PushStyleColor(ImGuiCol_Text, colour);
            ImGui::TextUnformatted(text);
            ImGui::PopStyleColor();
            ImGui::PopFont();
        }

        // As put(), ending at `right`.
        void put_right(f32 right, f32 y, f32 height, ImU32 colour, char const* text)
        {
            ImGui::PushFont(nullptr, height);
            f32 const width = ImGui::CalcTextSize(text).x;
            ImGui::PopFont();
            put(ImVec2{right - width, y}, height, colour, text);
        }
    }

    void flight_page(Readings const& readings)
    {
        FlightData const& data = readings.held;

        f32 const width = ImGui::GetWindowSize().x;
        f32 const unit  = width - style::kPageMargin - 88.0f;   // where units start
        f32       y     = 0.5f * style::kPageMargin;

        put(ImVec2{style::kPageMargin, y}, style::kPageTitle, style::kDim, "FLIGHT");
        put_right(width - style::kPageMargin, y, style::kPageTitle, data.assist ? style::kGood : style::kWarning,
                  data.assist ? "ASSIST" : "RAW");
        y += style::kPageRow + 0.4f * style::kPageMargin;

        auto const row = [&](char const* label, char const* format, f64 value, char const* units) {
            char number[32];
            std::snprintf(number, sizeof(number), format, value);
            put(ImVec2{style::kPageMargin, y}, style::kPageText, style::kDim, label);
            put_right(unit - 12.0f, y, style::kPageText, style::kText, number);
            put(ImVec2{unit, y + 0.8f * (style::kPageText - style::kPageUnit)}, style::kPageUnit, style::kDim, units);
            y += style::kPageRow;
        };
        row("ALT", "%.3f", data.altitude / 1000.0, "km");
        row("SPD", "%.2f", data.speed, "m/s");
        row("V/S", "%+.2f", data.vertical, "m/s");
        row("THR", "%+.0f", data.throttle * 100.0, "%");
        row("ACC", "%.3f", data.engines, "g");
        row("PITCH", "%+.2f", data.rates.x, "deg/s");
        row("YAW", "%+.2f", data.rates.y, "deg/s");
        row("ROLL", "%+.2f", data.rates.z, "deg/s");
    }
}
