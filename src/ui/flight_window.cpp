#include "core/pch.hpp"

#include "ui/flight_window.hpp"

#include <imgui.h>

namespace encke
{
    void flight_window(physics::ShipFlight const& flight, f64vec3 const& up, f64 altitude)
    {
        constexpr f64 kGravity = 9.80665;
        f64vec3 const rates    = glm::degrees(flight.spin);

        // In the corner whatever the window's size.
        ImVec2 const size = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2{size.x - 10.0f, size.y - 10.0f}, ImGuiCond_Always, ImVec2{1.0f, 1.0f});
        if (ImGui::Begin("Flight", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text("Altitude   %10.3f km", altitude / 1000.0);
            ImGui::Text("Speed      %10.2f m/s", glm::length(flight.velocity));
            ImGui::Text("Vertical   %+10.2f m/s", glm::dot(flight.velocity, up));
            ImGui::Separator();
            ImGui::Text("Throttle   %+10.0f %%", glm::clamp(flight.controls.thrust, -1.0, 1.0) * 100.0);
            ImGui::Text("Engines    %10.3f g", glm::length(flight.acceleration) / kGravity);
            ImGui::Separator();
            ImGui::Text("Pitch      %+10.2f deg/s", rates.x);
            ImGui::Text("Yaw        %+10.2f deg/s", rates.y);
            ImGui::Text("Roll       %+10.2f deg/s", rates.z);
            ImGui::Separator();
            ImGui::Text("Assist     %10s", flight.controls.assist ? "on" : "OFF");
        }
        ImGui::End();
    }
}
