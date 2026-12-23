#include "core/pch.hpp"

#include "ui/instruments/pages.hpp"
#include "ui/instruments/style.hpp"

namespace encke::instruments
{
    void standby_page(FlightData const&)
    {
        constexpr char const* kLabel = "STANDBY";

        ImGui::PushFont(nullptr, style::kPageTitle);
        ImVec2 const size = ImGui::GetWindowSize();
        ImVec2 const text = ImGui::CalcTextSize(kLabel);
        ImGui::SetCursorPos(ImVec2{0.5f * (size.x - text.x), 0.5f * (size.y - text.y)});
        ImGui::PushStyleColor(ImGuiCol_Text, style::kDim);
        ImGui::TextUnformatted(kLabel);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }
}
