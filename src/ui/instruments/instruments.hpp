#pragma once

#include "render/instrument_atlas.hpp"
#include "render/overlay.hpp"
#include "ui/instruments/pages.hpp"
#include "ui/paint/font.hpp"
#include "ui/paint/paint_vulkan.hpp"
#include "ui/paint/painter.hpp"

namespace encke::instruments
{
    // The ship's instruments: the dome's overlay and the displays' pages, drawn
    // into the one image the renderer shows on them (render/instrument_atlas).
    class Instruments final : public Overlay
    {
    public:
        Instruments() = default;
        ~Instruments() override;

        Instruments(Instruments const&)            = delete;
        Instruments& operator=(Instruments const&) = delete;
        Instruments(Instruments&&)                 = delete;
        Instruments& operator=(Instruments&&)      = delete;

        // `fonts` need not have any yet, and outlives the last prepare().
        bool init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless,
                  paint::Fonts& fonts, u32 frames_in_flight);

        // The device must be idle.
        void shutdown();

        // Paints the pages of the scene's displays as last drawn
        // (Pages::Result::Drawn), and the dome's overlay from their readings.
        // `images` is as paint_page's.
        void paint(Scene const& scene, Pages const& pages, span<u32 const> images);

        void prepare(VkCommandBuffer command, u32 slot) override;
        void record(VkCommandBuffer command) override;

    private:
        paint::Fonts*      fonts_ = nullptr;
        paint::Painter     painter_;
        paint::PaintVulkan renderer_;
    };
}
