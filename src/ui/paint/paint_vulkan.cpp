#include "core/pch.hpp"

#include "ui/paint/paint_vulkan.hpp"

#include "core/log.hpp"
#include "core/memory.hpp"
#include "render/commands.hpp"
#include "ui/paint/font.hpp"
#include "ui/paint/painter.hpp"
#include "vulkan/allocator.hpp"
#include "vulkan/bindless.hpp"
#include "vulkan/device.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace encke::paint
{
    namespace
    {
        constexpr VkVertexInputBindingDescription kBindings[]{
            {.binding = 0, .stride = sizeof(Shape), .inputRate = VK_VERTEX_INPUT_RATE_INSTANCE},
        };

        constexpr VkVertexInputAttributeDescription kAttributes[]{
            {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = offsetof(Shape, middle)},
            {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = offsetof(Shape, across)},
            {.location = 2, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = offsetof(Shape, up)},
            {.location = 3, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = offsetof(Shape, half)},
            {.location = 4, .binding = 0, .format = VK_FORMAT_R32G32B32A32_SFLOAT, .offset = offsetof(Shape, numbers)},
            {.location = 5, .binding = 0, .format = VK_FORMAT_R8G8B8A8_UNORM, .offset = offsetof(Shape, colour)},
            {.location = 6, .binding = 0, .format = VK_FORMAT_R32_UINT, .offset = offsetof(Shape, kind)},
            {.location = 7, .binding = 0, .format = VK_FORMAT_R8G8B8A8_UNORM, .offset = offsetof(Shape, colour_to)},
            {.location = 8, .binding = 0, .format = VK_FORMAT_R32_UINT, .offset = offsetof(Shape, image)},
        };

        // With room to spare, so that a page that grows a little each frame
        // does not want a new one every frame.
        bool reserve(Buffer& buffer, VulkanAllocator const& allocator, VkDeviceSize bytes, VkBufferUsageFlags usage)
        {
            if (buffer.handle() != VK_NULL_HANDLE && buffer.size() >= bytes)
            {
                return true;
            }
            buffer.shutdown();
            return buffer.init_mapped(allocator, std::max<VkDeviceSize>(bytes + bytes / 2, 64 * 1024), usage);
        }
    }

    PaintVulkan::~PaintVulkan()
    {
        shutdown();
    }

    bool PaintVulkan::init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless,
                           VkFormat target, VkExtent2D extent, u32 frames_in_flight)
    {
        allocator_ = &allocator;
        bindless_  = &bindless;
        target_    = target;
        extent_    = extent;
        push_      = gpu::Push{};

        push_.ui_texture = BindlessSet::kInvalid;

        Image::Config const image{
            .format = VK_FORMAT_R8_UNORM,
            .usage  = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
            .name   = "letters",
        };
        if (!letters_.init(allocator, device, image, VkExtent2D{Fonts::kImageSize, Fonts::kImageSize}))
        {
            return false;
        }

        GraphicsPipeline::Config const config{
            .spirv_name         = "paint.spv",
            .colour_formats     = span<VkFormat const>{&target_, 1},
            .depth_format       = VK_FORMAT_UNDEFINED,
            .depth_write        = false,
            .bindings           = kBindings,
            .attributes         = kAttributes,
            .cull_mode          = VK_CULL_MODE_NONE,
            .alpha_blend        = true,
            .set_layout         = bindless.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };
        if (!pipeline_.init(device, config))
        {
            return false;
        }

        // Clamped, or a picture's edge would mix with the one across from it.
        device_ = &device;
        VkSamplerCreateInfo const sampler{
            .sType                   = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .pNext                   = nullptr,
            .flags                   = 0,
            .magFilter               = VK_FILTER_LINEAR,
            .minFilter               = VK_FILTER_LINEAR,
            .mipmapMode              = VK_SAMPLER_MIPMAP_MODE_LINEAR,
            .addressModeU            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeV            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeW            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .mipLodBias              = 0.0f,
            .anisotropyEnable        = VK_FALSE,
            .maxAnisotropy           = 1.0f,
            .compareEnable           = VK_FALSE,
            .compareOp               = VK_COMPARE_OP_ALWAYS,
            .minLod                  = 0.0f,
            .maxLod                  = VK_LOD_CLAMP_NONE,
            .borderColor             = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
            .unnormalizedCoordinates = VK_FALSE,
        };
        if (VkResult const result = vkCreateSampler(device.handle(), &sampler, memory::vulkan_callbacks(), &sampler_);
            result != VK_SUCCESS)
        {
            log::vk_error("vkCreateSampler (images)", result);
            return false;
        }
        push_.ui_sampler = bindless.add_sampler(sampler_);

        for (u32 index = 0; index < frames_in_flight; ++index)
        {
            slots_.push_back(std::make_unique<Slot>());
        }

        // +Y down, as the framebuffer, so the viewport is not flipped.
        push_.ui_transform = f32vec4{2.0f / static_cast<f32>(extent.width), 2.0f / static_cast<f32>(extent.height),
                                     -1.0f, -1.0f};
        push_.ui_texture   = bindless.add_sampled_image(letters_.view(), VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL);
        return push_.ui_texture != BindlessSet::kInvalid;
    }

    bool PaintVulkan::upload(Fonts& fonts, VkCommandBuffer command, Slot& slot)
    {
        Fonts::Area const area = fonts.take_changed();
        if (area.width == 0)
        {
            return filled_;
        }
        if (!reserve(slot.letters, *allocator_, VkDeviceSize{area.width} * area.height, VK_BUFFER_USAGE_TRANSFER_SRC_BIT))
        {
            return false;
        }
        auto* const     to   = static_cast<u8*>(slot.letters.mapped());
        u8 const* const from = fonts.image().data() + size_t{area.y} * Fonts::kImageSize + area.x;
        for (size_t row = 0; row < area.height; ++row)
        {
            std::memcpy(to + row * area.width, from + row * Fonts::kImageSize, area.width);
        }

        // The frame before may still read the image: the first scope reaches
        // back to it. It reads none of the letters that are new, and the
        // others are written over with what they are.
        Transition const write[]{
            {letters_.handle(), filled_ ? VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
             filled_ ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_2_NONE, 0,
             VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT},
        };
        barrier(command, write);
        VkBufferImageCopy const region{
            .bufferOffset      = 0,
            .bufferRowLength   = 0,
            .bufferImageHeight = 0,
            .imageSubresource  = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
            .imageOffset       = {static_cast<i32>(area.x), static_cast<i32>(area.y), 0},
            .imageExtent       = {area.width, area.height, 1},
        };
        vkCmdCopyBufferToImage(command, slot.letters.handle(), letters_.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               1, &region);
        Transition const read[]{
            {letters_.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
             VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT},
        };
        barrier(command, read);
        filled_ = true;
        return true;
    }

    void PaintVulkan::prepare(Painter const& painter, Fonts& fonts, VkCommandBuffer command, u32 slot_index)
    {
        slot_      = slot_index;
        Slot& slot = *slots_[slot_index];
        slot.ready = upload(fonts, command, slot);

        span<Shape const> const shapes = painter.shapes();
        slot.ready = slot.ready && !shapes.empty() &&
                     reserve(slot.shapes, *allocator_, shapes.size_bytes(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        if (slot.ready)
        {
            std::memcpy(slot.shapes.mapped(), shapes.data(), shapes.size_bytes());
        }
    }

    void PaintVulkan::record(Painter const& painter, VkCommandBuffer command)
    {
        Slot const& slot = *slots_[slot_];
        if (!slot.ready)
        {
            return;
        }
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());
        VkDescriptorSet const set = bindless_->set();
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.layout(), 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(command, pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push_), &push_);

        VkViewport const viewport{
            .x        = 0.0f,
            .y        = 0.0f,
            .width    = static_cast<f32>(extent_.width),
            .height   = static_cast<f32>(extent_.height),
            .minDepth = 0.0f,
            .maxDepth = 1.0f,
        };
        vkCmdSetViewport(command, 0, 1, &viewport);
        VkBuffer const     buffer = slot.shapes.handle();
        VkDeviceSize const offset = 0;
        vkCmdBindVertexBuffers(command, 0, 1, &buffer, &offset);

        for (Batch const& batch : painter.batches())
        {
            if (batch.count == 0 || batch.clip.width == 0 || batch.clip.height == 0)
            {
                continue;
            }
            VkRect2D const scissor{
                .offset = {static_cast<i32>(batch.clip.x), static_cast<i32>(batch.clip.y)},
                .extent = {batch.clip.width, batch.clip.height},
            };
            vkCmdSetScissor(command, 0, 1, &scissor);
            vkCmdDraw(command, 6, batch.count, 0, batch.first);
        }
    }

    void PaintVulkan::shutdown()
    {
        if (allocator_ == nullptr)
        {
            return;
        }
        if (push_.ui_texture != BindlessSet::kInvalid)
        {
            bindless_->release_sampled_image(push_.ui_texture);
        }
        slots_.clear();
        pipeline_.shutdown();
        letters_.shutdown();
        if (sampler_ != VK_NULL_HANDLE)
        {
            vkDestroySampler(device_->handle(), sampler_, memory::vulkan_callbacks());
            sampler_ = VK_NULL_HANDLE;
        }
        filled_   = false;
        allocator_ = nullptr;
    }
}
