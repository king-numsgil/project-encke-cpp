#include "core/pch.hpp"

#include "ui/instruments/instruments.hpp"

#include "mods/mod_host.hpp"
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

        mods::wire::ShipData ship_data(FlightData const& data)
        {
            return mods::wire::ShipData{
                .altitude       = data.altitude,
                .speed          = data.speed,
                .vertical_speed = data.vertical,
                .throttle       = data.throttle,
                .engine_g       = data.engines,
                .pitch_rate     = data.rates.x,
                .yaw_rate       = data.rates.y,
                .roll_rate      = data.rates.z,
                .place_x        = data.place.x,
                .place_y        = data.place.y,
                .place_z        = data.place.z,
                .velocity_x     = data.velocity.x,
                .velocity_y     = data.velocity.y,
                .velocity_z     = data.velocity.z,
                .body_radius    = data.body_radius,
                .body_air       = data.body_air,
                .body_pull      = data.body_pull,
                .boost          = data.boost,
                .assist         = data.assist,
            };
        }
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

    vector<mods::wire::DisplayInfo> Instruments::displays(Scene const& scene)
    {
        vector<mods::wire::DisplayInfo> infos;
        for (Scene::Display const& display : scene.displays)
        {
            infos.push_back(mods::wire::DisplayInfo{
                .name        = display.name.data(),
                .name_length = static_cast<i32>(display.name.size()),
                .width       = static_cast<f32>(display.region.width) / display_scale(display.region),
                .height      = kDisplayUnits,
            });
        }
        return infos;
    }

    Instruments::Result Instruments::update(Scene& scene, f64 seconds, mods::ModHost const& mods, bool loading)
    {
        optional<FlightData> const data = gather(scene);
        if (context_ == nullptr || !data.has_value())
        {
            return Result::Nothing;
        }
        readings_.take(*data, seconds);

        // The dome's characters go into the font's image before any page's,
        // and how high they are is not known before its model is there. A
        // ship without a dome shows its pages once nothing more is coming.
        if (!data->dome.has_value() && loading)
        {
            return Result::Nothing;
        }

        pages_.assign(scene.displays.size(), mods::wire::DisplayFrame{});
        domes_lit_.assign(scene.domes, 1);
        glows_.assign(scene.glows, f32vec4{0.0f});
        mods::wire::ShipData const live = ship_data(readings_.live);
        mods::wire::ShipData const held = ship_data(readings_.held);
        if (!mods.draw_client(mods::wire::ClientFrame{
                .live          = &live,
                .held          = &held,
                .displays      = pages_.data(),
                .display_count = static_cast<i32>(pages_.size()),
                .dome_count    = static_cast<i32>(domes_lit_.size()),
                .domes_lit     = domes_lit_.data(),
                .glows         = glows_.empty() ? nullptr : &glows_.front().x,
                .glow_count    = static_cast<i32>(glows_.size()),
            }))
        {
            return Result::Faulted;
        }
        displays_lit_.clear();
        for (mods::wire::DisplayFrame const& page : pages_)
        {
            displays_lit_.push_back(page.lit ? 1 : 0);
        }
        scene.set_lit(displays_lit_, domes_lit_);
        scene.set_glows(glows_);

        Current const current{*this};
        // Nothing here moves by itself, so any step will do; this one keeps
        // captures the same.
        ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
        ImGui::NewFrame();
        // The dome's first, so that no page, a mod's included, moves them.
        // Then the pages', in the order they use them, which is the same on
        // every run.
        if (data->dome.has_value())
        {
            bake(dome_text_height(kDome, *data->dome));
        }
        for (size_t index = 0; index < pages_.size(); ++index)
        {
            for (mods::wire::DrawCommand const& command : commands_of(pages_[index]))
            {
                if (command.kind == mods::wire::DrawKind::Text)
                {
                    bake(command.size * display_scale(scene.displays[index].region));
                }
            }
        }
        dome_hud(*ImGui::GetBackgroundDrawList(), kDome, readings_);

        constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0f, 0.0f});
        for (size_t index = 0; index < pages_.size(); ++index)
        {
            Region const& region = scene.displays[index].region;
            ImGui::SetNextWindowPos(ImVec2{static_cast<f32>(region.x), static_cast<f32>(region.y)});
            ImGui::SetNextWindowSize(ImVec2{static_cast<f32>(region.width), static_cast<f32>(region.height)});
            ImGui::PushStyleColor(ImGuiCol_WindowBg, pages_[index].back);
            if (ImGui::Begin(scene.displays[index].name.c_str(), nullptr, kFlags))
            {
                paint_page(*ImGui::GetWindowDrawList(), region, pages_[index]);
            }
            ImGui::End();
            ImGui::PopStyleColor();
        }
        ImGui::PopStyleVar(3);
        ImGui::Render();
        return Result::Drawn;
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
