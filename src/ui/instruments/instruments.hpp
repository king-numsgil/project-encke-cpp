#pragma once

#include "render/renderer.hpp"
#include "ui/imgui_vulkan.hpp"
#include "ui/instruments/flight_data.hpp"

struct ImGuiContext;
struct ImPlotContext;

namespace encke
{
    class Scene;
}

namespace encke::instruments
{
    // The ship's instruments: an ImGui of its own, apart from the overlay's,
    // that draws the dome's overlay and the displays' pages into the one image
    // the renderer shows on them (render/instrument_atlas). It takes no input
    // and keeps no settings.
    class Instruments final : public Renderer::Overlay
    {
    public:
        Instruments() = default;
        ~Instruments() override;

        Instruments(Instruments const&)            = delete;
        Instruments& operator=(Instruments const&) = delete;
        Instruments(Instruments&&)                 = delete;
        Instruments& operator=(Instruments&&)      = delete;

        // After ImGuiLayer, which installs ImGui's allocator.
        bool init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless,
                  u32 frames_in_flight);
        void shutdown();

        // Draws this frame's from the scene as last updated, `seconds` after
        // the last. False, and nothing to show, when it has no flown ship.
        bool update(Scene const& scene, f64 seconds);

        void prepare(VkCommandBuffer command, u32 slot) override;
        void record(VkCommandBuffer command) override;

    private:
        // Makes this ImGui the current one while it lives.
        class Current;

        // Every printable ASCII character at `height`, into the font's image,
        // once. ImGui would bake each as it is first drawn, so where it lay,
        // and by a rounding how it looked, depended on whether the dome or a
        // page drew first, which is a race between their model's loading and
        // the first frame.
        void bake(f32 height);
        vector<f32> baked_;

        ImGuiContext*  context_ = nullptr;
        ImPlotContext* plot_    = nullptr;
        ImGuiVulkan    renderer_;
        Readings       readings_;
    };
}
