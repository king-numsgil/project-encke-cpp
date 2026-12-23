#include "core/pch.hpp"

#include "render/commands.hpp"

#include "render/formats.hpp"
#include "vulkan/context.hpp"

namespace encke
{
    void barrier(VkCommandBuffer command, span<Transition const> transitions, span<VkMemoryBarrier2 const> memory)
    {
        array<VkImageMemoryBarrier2, 16> images{};
        size_t const count = transitions.size();

        for (size_t i = 0; i < count; ++i)
        {
            Transition const& t = transitions[i];
            images[i] = VkImageMemoryBarrier2{
                .sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                .pNext               = nullptr,
                .srcStageMask        = t.src_stage,
                .srcAccessMask       = t.src_access,
                .dstStageMask        = t.dst_stage,
                .dstAccessMask       = t.dst_access,
                .oldLayout           = t.from,
                .newLayout           = t.to,
                .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .image               = t.image,
                .subresourceRange    = {t.aspect, 0, 1, 0, 1},
            };
        }

        VkDependencyInfo const dependency{
            .sType                    = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .pNext                    = nullptr,
            .dependencyFlags          = 0,
            .memoryBarrierCount       = static_cast<u32>(memory.size()),
            .pMemoryBarriers          = memory.data(),
            .bufferMemoryBarrierCount = 0,
            .pBufferMemoryBarriers    = nullptr,
            .imageMemoryBarrierCount  = static_cast<u32>(count),
            .pImageMemoryBarriers     = images.data(),
        };

        vkCmdPipelineBarrier2(command, &dependency);
    }

    VkMemoryBarrier2 compute_to_compute(VkAccessFlags2 src, VkAccessFlags2 dst)
    {
        return VkMemoryBarrier2{
            .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
            .pNext         = nullptr,
            .srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            .srcAccessMask = src,
            .dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            .dstAccessMask = dst,
        };
    }

    VkRenderingAttachmentInfo colour_attachment(VkImageView view, VkClearColorValue clear)
    {
        return VkRenderingAttachmentInfo{
            .sType              = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .pNext              = nullptr,
            .imageView          = view,
            .imageLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .resolveMode        = VK_RESOLVE_MODE_NONE,
            .resolveImageView   = VK_NULL_HANDLE,
            .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .loadOp             = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp            = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue         = {.color = clear},
        };
    }

    VkRenderingAttachmentInfo depth_attachment(VkImageView view)
    {
        return VkRenderingAttachmentInfo{
            .sType              = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .pNext              = nullptr,
            .imageView          = view,
            .imageLayout        = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            .resolveMode        = VK_RESOLVE_MODE_NONE,
            .resolveImageView   = VK_NULL_HANDLE,
            .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .loadOp             = VK_ATTACHMENT_LOAD_OP_CLEAR,
            // Read later by lighting, so kept.
            .storeOp            = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue         = {.depthStencil = {kClearDepth, 0}},
        };
    }

    VkDrawIndexedIndirectCommand draw_command(GeometryPool::Range const& range, u32 instance)
    {
        return VkDrawIndexedIndirectCommand{
            .indexCount    = range.index_count,
            .instanceCount = 1,
            .firstIndex    = range.first_index,
            .vertexOffset  = static_cast<i32>(range.first_vertex),
            .firstInstance = instance,
        };
    }

    void set_viewport(VkCommandBuffer command, VkExtent2D extent)
    {
        VkViewport const viewport = flipped_viewport(static_cast<f32>(extent.width),
                                                     static_cast<f32>(extent.height));
        VkRect2D const scissor{.offset = {0, 0}, .extent = extent};
        vkCmdSetViewport(command, 0, 1, &viewport);
        vkCmdSetScissor(command, 0, 1, &scissor);
    }
}
