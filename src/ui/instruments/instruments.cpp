#include "core/pch.hpp"

#include "ui/instruments/instruments.hpp"

#include "platform/paths.hpp"
#include "render/scene.hpp"
#include "ui/instruments/dome_hud.hpp"
#include "ui/instruments/page_painter.hpp"

namespace encke::instruments
{
    Instruments::~Instruments()
    {
        shutdown();
    }

    bool Instruments::init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless,
                           u32 frames_in_flight)
    {
        return font_.init(asset_directory() / "fonts" / "ProggyForever-Regular.ttf") &&
               renderer_.init(allocator, device, bindless, kAtlasFormat, VkExtent2D{kAtlasWidth, kAtlasHeight},
                              frames_in_flight);
    }

    void Instruments::paint(Scene const& scene, Pages const& pages, span<u32 const> images)
    {
        painter_.clear();
        dome_hud(painter_, kDome, pages.readings());

        span<mods::wire::DisplayFrame const> const frames = pages.frames();
        for (size_t index = 0; index < frames.size(); ++index)
        {
            paint_page(painter_, scene.displays[index].region, frames[index], images);
        }
    }

    void Instruments::prepare(VkCommandBuffer command, u32 slot)
    {
        renderer_.prepare(painter_, font_, command, slot);
    }

    void Instruments::record(VkCommandBuffer command)
    {
        renderer_.record(painter_, command);
    }

    void Instruments::shutdown()
    {
        renderer_.shutdown();
        painter_.clear();
        font_.shutdown();
    }
}
