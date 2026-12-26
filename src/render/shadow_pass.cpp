#include "core/pch.hpp"

#include "render/shadow_pass.hpp"

#include "config/render.hpp"

#include "core/log.hpp"
#include "core/memory.hpp"
#include "render/asset_streamer.hpp"
#include "render/commands.hpp"
#include "render/formats.hpp"
#include "vulkan/allocator.hpp"
#include "vulkan/device.hpp"

#include <algorithm>
#include <cstring>

namespace encke
{
    using config::kMaxObjects;
    using config::kShadowViewCount;

    bool ShadowPass::init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless)
    {
        device_ = &device;

        for (FrameBuffers& buffers : frames_)
        {
            if (!buffers.matrices.init_mapped(allocator, u64{kShadowViewCount} * kMaxObjects * sizeof(f32mat4),
                                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) ||
                !buffers.draws.init_mapped(
                    allocator, u64{kShadowViewCount} * kMaxObjects * sizeof(VkDrawIndexedIndirectCommand),
                    VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT))
            {
                return false;
            }
            buffers.matrices_handle = bindless.add_storage_buffer(buffers.matrices.handle(), buffers.matrices.size());
        }

        if (!create_maps(allocator, bindless))
        {
            return false;
        }

        // Depth only. Clamped, so cascade casters nearer the sun than the near
        // plane flatten onto it and still cast; biased per pass.
        GraphicsPipeline::Config const config{
            .spirv_name         = "shadow_depth.spv",
            .fragment_entry     = nullptr,
            .colour_formats     = {},
            .depth_format       = kShadowFormat,
            .bindings           = kVertexBindings,
            .attributes         = kPositionAttributes,
            .cull_mode          = VK_CULL_MODE_BACK_BIT,
            .depth_clamp        = true,
            .depth_bias         = true,
            .alpha_blend        = false,
            .set_layout         = bindless.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        GraphicsPipeline::Config cutout_config = config;
        cutout_config.vertex_entry             = "cutout_vertex";
        cutout_config.fragment_entry           = "cutout_fragment";
        cutout_config.attributes               = kPositionUvAttributes;
        cutout_config.cull_mode                = VK_CULL_MODE_NONE;

        return pipeline_.init(device, config) && cutout_pipeline_.init(device, cutout_config);
    }

    bool ShadowPass::create_maps(VulkanAllocator const& allocator, BindlessSet& bindless)
    {
        for (u32 index = 0; index < kShadowViewCount; ++index)
        {
            u32 const         size = config::shadow_resolution(index);
            char const* const name = index < config::kCascadeCount        ? "shadow cascade"
                                     : index == config::kPlanetShadowView ? "shadow planet"
                                                                          : "shadow spot";

            if (!maps_[index].init(
                    allocator, *device_,
                    {kShadowFormat,
                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                     VK_IMAGE_ASPECT_DEPTH_BIT, name},
                    VkExtent2D{size, size}))
            {
                return false;
            }

            map_handles_[index] =
                bindless.add_sampled_image(maps_[index].view(), VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL);
        }

        // Hardware PCF: each tap is a bilinear blend of four comparisons.
        // GREATER_OR_EQUAL because depth is reversed; the black border reads
        // as depth 0, infinitely far, so off-map lookups come out lit.
        VkSamplerCreateInfo const info{
            .sType                   = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .pNext                   = nullptr,
            .flags                   = 0,
            .magFilter               = VK_FILTER_LINEAR,
            .minFilter               = VK_FILTER_LINEAR,
            .mipmapMode              = VK_SAMPLER_MIPMAP_MODE_NEAREST,
            .addressModeU            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
            .addressModeV            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
            .addressModeW            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
            .mipLodBias              = 0.0f,
            .anisotropyEnable        = VK_FALSE,
            .maxAnisotropy           = 1.0f,
            .compareEnable           = VK_TRUE,
            .compareOp               = VK_COMPARE_OP_GREATER_OR_EQUAL,
            .minLod                  = 0.0f,
            .maxLod                  = 0.0f,
            .borderColor             = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
            .unnormalizedCoordinates = VK_FALSE,
        };

        VkResult const result = vkCreateSampler(device_->handle(), &info, memory::vulkan_callbacks(), &sampler_);
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkCreateSampler (shadow)", result);
            return false;
        }
        sampler_handle_ = bindless.add_sampler(sampler_);

        return true;
    }

    void ShadowPass::upload(RenderList const& list, AssetManager const& assets, AssetStreamer const& streamer,
                            f64 aspect, u32 slot)
    {
        Starlight const star = list.star.value_or(Starlight{});
        plan_shadows(list.camera, star.direction, list.planet, list.objects, list.lights, aspect, plan_);

        // Each map's casters: one indirect draw per caster, its
        // firstInstance the matrix slot, world -> map clip composed with
        // each model matrix in f64. No view is involved.
        FrameBuffers& buffers           = frames_[slot];
        u32 const     object_count      = static_cast<u32>(list.objects.size());
        u32 const     shadow_view_count = plan_.view_count();
        auto* const   matrices         = static_cast<f32mat4*>(buffers.matrices.mapped());
        auto* const   draws             = static_cast<VkDrawIndexedIndirectCommand*>(buffers.draws.mapped());

        has_holes_.clear();
        for (RenderObject const& object : list.objects)
        {
            has_holes_.push_back(streamer.cuts_holes(object.renderable.material, assets) ? 1 : 0);
        }

        for (u32 index = 0; index < shadow_view_count; ++index)
        {
            ShadowMapView const& map           = plan_.views[index];
            f64mat4 const        world_to_clip = map.projection * map.light_view;

            u32& casters = draws_[index];
            casters      = 0;
            for (u32 object = 0; object < object_count; ++object)
            {
                // An impostor's mesh is only the cover its sphere is traced
                // under, and the body's shadow is the lighting pass's.
                RenderObject const&        caster = list.objects[object];
                GeometryPool::Range const* range  = streamer.mesh_range(caster.renderable.mesh);
                bool const impostor = caster.body_map.has_value() && caster.body_map->impostor;
                // What is indoors gets no sun, and the hull around it casts the
                // shadow. Lamps still see it.
                bool const kept_out =
                    index < config::kCascadeCount
                        ? caster.indoors
                        : index == config::kPlanetShadowView &&
                              (!plan_.planet || !casts_planet_shadow(caster, list.camera.position));
                if (range == nullptr || !range->resident || impostor || kept_out ||
                    !map.may_cast(caster.bounds_centre, caster.bounds_radius))
                {
                    continue;
                }

                u32 const     matrix_slot = index * kMaxObjects + object;
                f32mat4 const matrix{world_to_clip * caster.model};
                std::memcpy(&matrices[matrix_slot], &matrix, sizeof(matrix));

                if (has_holes_[object] != 0)
                {
                    cutout_order_.push_back(draw_command(*range, matrix_slot));
                    continue;
                }
                draws[index * kMaxObjects + casters++] = draw_command(*range, matrix_slot);
            }

            // Every object is one draw at most, so these still fit.
            cutout_draws_[index] = static_cast<u32>(cutout_order_.size());
            std::ranges::copy(cutout_order_, draws + index * kMaxObjects + casters);
            cutout_order_.clear();
        }
        for (u32 index = shadow_view_count; index < kShadowViewCount; ++index)
        {
            draws_[index]        = 0;
            cutout_draws_[index] = 0;
        }
    }

    void ShadowPass::record(VkCommandBuffer command, gpu::Push const& push, AssetStreamer const& streamer, u32 slot)
    {
        u32 const shadow_view_count = plan_.view_count();

        // -- entry -----------------------------------------------------------
        // Single-copy, so the source stage covers last frame's reads, by
        // lighting and the debug views in compute. A barrier's first scope
        // reaches back through earlier submissions on the same queue.
        // UNDEFINED discards the old contents, which every pass clears.
        {
            constexpr VkPipelineStageFlags2 kCompute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            constexpr VkPipelineStageFlags2 kDepthTests =
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            constexpr VkAccessFlags2 kDepthWrite = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

            array<Transition, kShadowViewCount> entry{};
            for (u32 index = 0; index < shadow_view_count; ++index)
            {
                entry[index] = {maps_[index].handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, kCompute, 0,
                                kDepthTests, kDepthWrite, VK_IMAGE_ASPECT_DEPTH_BIT};
            }
            if (shadow_view_count > 0)
            {
                barrier(command, span<Transition const>{entry.data(), shadow_view_count});
            }
        }

        // -- the maps --------------------------------------------------------
        // Depth only, before the G-buffer. Nothing here waits on the acquire
        // semaphore, which gates colour output only.
        // Every pass draws from the one geometry pool, bound once here: vertex
        // and index buffers are command buffer state, not pipeline state.
        constexpr VkDeviceSize kDrawStride = sizeof(VkDrawIndexedIndirectCommand);
        streamer.geometry().bind(command);

        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());
        vkCmdPushConstants(command, pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
        for (u32 index = 0; index < shadow_view_count; ++index)
        {
            u32 const        size = config::shadow_resolution(index);
            VkExtent2D const map_extent{size, size};

            VkRenderingAttachmentInfo const depth = depth_attachment(maps_[index].view());

            VkRenderingInfo const rendering{
                .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
                .pNext                = nullptr,
                .flags                = 0,
                .renderArea           = {.offset = {0, 0}, .extent = map_extent},
                .layerCount           = 1,
                .viewMask             = 0,
                .colorAttachmentCount = 0,
                .pColorAttachments    = nullptr,
                .pDepthAttachment     = &depth,
                .pStencilAttachment   = nullptr,
            };

            vkCmdBeginRendering(command, &rendering);
            // Flipped like the frame, so lookups share ndc_to_uv with it.
            set_viewport(command, map_extent);
            vkCmdSetDepthBias(command, config::render().shadows.bias_constant, 0.0f,
                              config::render().shadows.bias_slope);

            // Still begun and cleared with no casters: lighting samples every
            // map the plan names.
            if (draws_[index] > 0)
            {
                vkCmdDrawIndexedIndirect(command, frames_[slot].draws.handle(),
                                         index * kMaxObjects * kDrawStride,
                                         draws_[index], static_cast<u32>(kDrawStride));
            }
            if (cutout_draws_[index] > 0)
            {
                // The layouts are alike, so the push constants stay.
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, cutout_pipeline_.handle());
                vkCmdDrawIndexedIndirect(command, frames_[slot].draws.handle(),
                                         (index * kMaxObjects + draws_[index]) * kDrawStride,
                                         cutout_draws_[index], static_cast<u32>(kDrawStride));
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());
            }

            vkCmdEndRendering(command);
        }

        // Readable by every view's lighting, in compute.
        {
            array<Transition, kShadowViewCount> reads{};
            for (u32 index = 0; index < shadow_view_count; ++index)
            {
                reads[index] = {maps_[index].handle(), VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT};
            }
            if (shadow_view_count > 0)
            {
                barrier(command, span<Transition const>{reads.data(), shadow_view_count});
            }
        }
    }

    void ShadowPass::shutdown()
    {
        if (device_ == nullptr)
        {
            return;
        }

        pipeline_.shutdown();
        cutout_pipeline_.shutdown();
        for (FrameBuffers& buffers : frames_)
        {
            buffers.matrices.shutdown();
            buffers.draws.shutdown();
        }
        for (Image& map : maps_)
        {
            map.shutdown();
        }
        if (sampler_ != VK_NULL_HANDLE)
        {
            vkDestroySampler(device_->handle(), sampler_, memory::vulkan_callbacks());
            sampler_ = VK_NULL_HANDLE;
        }
        device_ = nullptr;
    }
}
