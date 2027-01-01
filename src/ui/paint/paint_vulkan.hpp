#pragma once

#include "render/gpu_types.hpp"
#include "render/pipeline.hpp"
#include "vulkan/buffer.hpp"
#include "vulkan/image.hpp"

namespace encke
{
    class BindlessSet;
    class VulkanAllocator;
    class VulkanDevice;
}

namespace encke::paint
{
    class Fonts;
    class Painter;

    // Draws a Painter's shapes: one instanced draw a batch, and the whole of
    // what they look like in shaders/paint.slang.
    class PaintVulkan
    {
    public:
        PaintVulkan() = default;
        ~PaintVulkan();

        PaintVulkan(PaintVulkan const&)            = delete;
        PaintVulkan& operator=(PaintVulkan const&) = delete;
        PaintVulkan(PaintVulkan&&)                 = delete;
        PaintVulkan& operator=(PaintVulkan&&)      = delete;

        // `target` is what it draws into, an _SRGB format, `extent` large.
        bool init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless, VkFormat target,
                  VkExtent2D extent, u32 frames_in_flight);

        // The device must be idle.
        void shutdown();

        // Outside any rendering scope: uploads the shapes into `slot`, whose
        // last frame has retired, and the fonts' new letters.
        void prepare(Painter const& painter, Fonts& fonts, VkCommandBuffer command, u32 slot);

        // Inside the rendering scope: draws what was last prepared.
        void record(Painter const& painter, VkCommandBuffer command);

    private:
        struct Slot
        {
            Buffer shapes;
            Buffer letters;   // on their way into the image
            bool   ready = false;
        };

        bool upload(Fonts& fonts, VkCommandBuffer command, Slot& slot);

        VulkanAllocator const* allocator_ = nullptr;
        VulkanDevice const*    device_    = nullptr;
        BindlessSet*           bindless_  = nullptr;
        VkFormat               target_    = VK_FORMAT_UNDEFINED;
        VkExtent2D             extent_{};

        GraphicsPipeline pipeline_;
        VkSampler        sampler_ = VK_NULL_HANDLE;   // for pictures; letters have none
        Image            letters_;
        bool             filled_ = false;   // letters_ has been written at all

        vector<std::unique_ptr<Slot>> slots_;
        u32                           slot_ = 0;
        gpu::Push                     push_{};
    };
}
