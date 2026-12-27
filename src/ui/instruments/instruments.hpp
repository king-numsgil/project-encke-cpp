#pragma once

#include "mods/wire.generated.hpp"
#include "render/instrument_atlas.hpp"
#include "render/overlay.hpp"
#include "ui/imgui_vulkan.hpp"
#include "ui/instruments/flight_data.hpp"

struct ImGuiContext;
struct ImPlotContext;

namespace encke
{
    class Scene;

    namespace mods
    {
        class ModHost;
    }
}

namespace encke::instruments
{
    // The ship's instruments: an ImGui of its own, apart from the overlay's,
    // that draws the dome's overlay and the displays' pages into the one image
    // the renderer shows on them (render/instrument_atlas). It takes no input
    // and keeps no settings.
    class Instruments final : public Overlay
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

        // The scene's displays, for the mods whose pages they show. Their names
        // are the scene's.
        static vector<mods::wire::DisplayInfo> displays(Scene const& scene);

        enum class Result
        {
            Nothing,   // no flown ship, or its dome is still loading
            Drawn,
            Faulted,   // a page threw; ModHost::fault() has it
        };

        // Draws this frame's from the scene as last updated, `seconds` after
        // the last, the displays' pages by the mods. `loading` is whether more
        // of the scene's models may be on their way.
        // Which displays and domes have power, and how hot what glows is, by the
        // mods, goes into the scene (Scene::set_lit, set_glows).
        Result update(Scene& scene, f64 seconds, mods::ModHost const& mods, bool loading);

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

        // What the mods drew this frame, for each of the scene's displays.
        vector<mods::wire::DisplayFrame> pages_;

        // 1 for each display and each dome with power.
        vector<u8> displays_lit_;
        vector<u8> domes_lit_;

        // How hot each of the ship's glows is.
        vector<f32vec4> glows_;
    };
}
