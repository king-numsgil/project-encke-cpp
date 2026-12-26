#pragma once

#include "render/geometry_pool.hpp"

// What every pass records with: barriers, attachments, viewports, and the
// vertex layout the geometry pool is drawn through.
namespace encke
{
    struct Transition
    {
        VkImage               image;
        VkImageLayout         from;
        VkImageLayout         to;
        VkPipelineStageFlags2 src_stage;
        VkAccessFlags2        src_access;
        VkPipelineStageFlags2 dst_stage;
        VkAccessFlags2        dst_access;
        VkImageAspectFlags    aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    };

    // One vkCmdPipelineBarrier2 for a batch of image transitions, sixteen at
    // most, and optional global memory barriers.
    void barrier(VkCommandBuffer command, span<Transition const> transitions,
                 span<VkMemoryBarrier2 const> memory = {});

    VkMemoryBarrier2 compute_to_compute(VkAccessFlags2 src, VkAccessFlags2 dst);

    // Cleared and stored; the caller changes what it wants otherwise.
    VkRenderingAttachmentInfo colour_attachment(VkImageView view, VkClearColorValue clear);
    VkRenderingAttachmentInfo depth_attachment(VkImageView view);

    // One mesh, one instance: `instance` reaches the shader as
    // SV_VulkanInstanceID and says which object, or matrix, it is.
    VkDrawIndexedIndirectCommand draw_command(GeometryPool::Range const& range, u32 instance);

    // Flipped, and the scissor with it.
    void set_viewport(VkCommandBuffer command, VkExtent2D extent);

    // Workgroups that cover `items`.
    constexpr u32 groups(u32 items, u32 per_group)
    {
        return (items + per_group - 1) / per_group;
    }

    inline constexpr VkVertexInputBindingDescription kVertexBindings[]{
        {.binding = 0, .stride = sizeof(Vertex), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX},
    };

    inline constexpr VkVertexInputAttributeDescription kVertexAttributes[]{
        {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
         .offset = offsetof(Vertex, position)},
        {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
         .offset = offsetof(Vertex, normal)},
        {.location = 2, .binding = 0, .format = VK_FORMAT_R32G32B32A32_SFLOAT,
         .offset = offsetof(Vertex, tangent)},
        {.location = 3, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT,
         .offset = offsetof(Vertex, uv)},
    };

    // The shadow pass's for materials with holes.
    inline constexpr VkVertexInputAttributeDescription kPositionUvAttributes[]{
        {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
         .offset = offsetof(Vertex, position)},
        {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT,
         .offset = offsetof(Vertex, uv)},
    };

    // The shadow pass reads position only, from the same vertex buffers.
    inline constexpr VkVertexInputAttributeDescription kPositionAttributes[]{
        {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
         .offset = offsetof(Vertex, position)},
    };
}
