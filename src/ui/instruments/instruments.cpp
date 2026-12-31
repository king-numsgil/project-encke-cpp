#include "core/pch.hpp"

#include "ui/instruments/instruments.hpp"

#include "render/scene.hpp"
#include "ui/instruments/dome_hud.hpp"
#include "ui/instruments/page_painter.hpp"

#include <imgui.h>
#include <implot.h>

#include <algorithm>

namespace encke::instruments
{
    namespace
    {
        // Texels on a side, a power of two.
        constexpr int kFontImageSize = 2048;
    }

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
        // Room for many text heights from the start: ImGui grows a full image
        // by packing it afresh, which moves every character in it.
        io.Fonts->TexMinWidth  = kFontImageSize;
        io.Fonts->TexMinHeight = kFontImageSize;
        io.Fonts->AddFontDefaultVector();
        ImGui::StyleColorsDark();
        return renderer_.init(allocator, device, bindless, kAtlasFormat, frames_in_flight);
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

    void Instruments::paint(Scene const& scene, Pages const& pages)
    {
        Readings const&                            readings = pages.readings();
        span<mods::wire::DisplayFrame const> const frames   = pages.frames();

        Current const current{*this};
        // Nothing here moves by itself, so any step will do; this one keeps
        // captures the same.
        ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
        ImGui::NewFrame();
        // The dome's first, so that no page, a mod's included, moves them.
        // Then the pages', in the order they use them, which is the same on
        // every run.
        if (readings.live.dome.has_value())
        {
            bake(dome_text_height(kDome, *readings.live.dome));
        }
        for (size_t index = 0; index < frames.size(); ++index)
        {
            for (mods::wire::DrawCommand const& command : commands_of(frames[index]))
            {
                if (command.kind == mods::wire::DrawKind::Text)
                {
                    bake(command.size * display_scale(scene.displays[index].region));
                }
            }
        }
        dome_hud(*ImGui::GetBackgroundDrawList(), kDome, readings);

        constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0f, 0.0f});
        for (size_t index = 0; index < frames.size(); ++index)
        {
            Region const& region = scene.displays[index].region;
            ImGui::SetNextWindowPos(ImVec2{static_cast<f32>(region.x), static_cast<f32>(region.y)});
            ImGui::SetNextWindowSize(ImVec2{static_cast<f32>(region.width), static_cast<f32>(region.height)});
            ImGui::PushStyleColor(ImGuiCol_WindowBg, frames[index].back);
            if (ImGui::Begin(scene.displays[index].name.c_str(), nullptr, kFlags))
            {
                paint_page(*ImGui::GetWindowDrawList(), region, frames[index]);
            }
            ImGui::End();
            ImGui::PopStyleColor();
        }
        ImGui::PopStyleVar(3);
        ImGui::Render();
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
