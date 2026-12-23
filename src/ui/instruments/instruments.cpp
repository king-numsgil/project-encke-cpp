#include "core/pch.hpp"

#include "ui/instruments/instruments.hpp"

#include "ui/instruments/dome_hud.hpp"
#include "ui/instruments/pages.hpp"
#include "ui/instruments/style.hpp"

#include <imgui.h>
#include <implot.h>

#include <algorithm>

namespace encke::instruments
{
    class Instruments::Current
    {
    public:
        explicit Current(Instruments const& self)
            : context_{ImGui::GetCurrentContext()}, plot_{ImPlot::GetCurrentContext()}
        {
            ImGui::SetCurrentContext(self.context_);
            ImPlot::SetCurrentContext(self.plot_);
        }
        ~Current()
        {
            ImGui::SetCurrentContext(context_);
            ImPlot::SetCurrentContext(plot_);
        }

        Current(Current const&)            = delete;
        Current& operator=(Current const&) = delete;

    private:
        ImGuiContext*  context_;
        ImPlotContext* plot_;
    };

    Instruments::~Instruments()
    {
        shutdown();
    }

    bool Instruments::init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless,
                           u32 frames_in_flight)
    {
        ImGuiContext* const  outer      = ImGui::GetCurrentContext();
        ImPlotContext* const outer_plot = ImPlot::GetCurrentContext();
        context_                        = ImGui::CreateContext();
        plot_                           = ImPlot::CreateContext();
        ImGui::SetCurrentContext(outer);
        ImPlot::SetCurrentContext(outer_plot);

        Current const current{*this};
        ImGuiIO&      io = ImGui::GetIO();
        io.IniFilename   = nullptr;
        io.LogFilename   = nullptr;
        io.DisplaySize   = ImVec2{static_cast<f32>(kAtlasWidth), static_cast<f32>(kAtlasHeight)};
        io.Fonts->AddFontDefaultVector();
        ImGui::StyleColorsDark();
        return renderer_.init(allocator, device, bindless, Renderer::kInstrumentFormat, frames_in_flight);
    }

    void Instruments::bake(f32 height)
    {
        if (std::ranges::find(baked_, height) != baked_.end())
        {
            return;
        }
        baked_.push_back(height);

        ImFontBaked* const font = ImGui::GetFont()->GetFontBaked(height);
        for (ImWchar character = ' '; character <= '~'; ++character)
        {
            font->FindGlyph(character);
        }
    }

    bool Instruments::update(Scene const& scene, f64 seconds)
    {
        optional<FlightData> const data = gather(scene);
        if (context_ == nullptr || !data.has_value())
        {
            return false;
        }
        readings_.take(*data, seconds);

        Current const current{*this};
        // Nothing here moves by itself, so any step will do; this one keeps
        // captures the same.
        ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
        ImGui::NewFrame();
        // The pages' first, whether or not the dome is there yet.
        for (f32 const height : style::kPageHeights)
        {
            bake(height);
        }
        if (data->dome.has_value())
        {
            bake(dome_text_height(kDome, *data->dome));
        }
        dome_hud(*ImGui::GetBackgroundDrawList(), kDome, readings_);

        constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0f, 0.0f});
        ImGui::PushStyleColor(ImGuiCol_WindowBg, style::kPageBack);
        for (size_t slot = 0; slot < kMfds.size(); ++slot)
        {
            Region const& region = kMfds[slot].region;
            ImGui::SetNextWindowPos(ImVec2{static_cast<f32>(region.x), static_cast<f32>(region.y)});
            ImGui::SetNextWindowSize(ImVec2{static_cast<f32>(region.width), static_cast<f32>(region.height)});
            if (ImGui::Begin(string{kMfds[slot].screen}.c_str(), nullptr, kFlags))
            {
                kPages[slot](readings_);
            }
            ImGui::End();
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
        ImGui::Render();
        return true;
    }

    void Instruments::prepare(VkCommandBuffer command, u32 slot)
    {
        Current const current{*this};
        renderer_.prepare(ImGui::GetDrawData(), command, slot);
    }

    void Instruments::record(VkCommandBuffer command)
    {
        Current const current{*this};
        renderer_.record(ImGui::GetDrawData(), command);
    }

    void Instruments::shutdown()
    {
        if (context_ == nullptr)
        {
            return;
        }
        {
            Current const current{*this};
            renderer_.shutdown();
        }
        ImPlot::DestroyContext(plot_);
        ImGui::DestroyContext(context_);
        plot_    = nullptr;
        context_ = nullptr;
    }
}
