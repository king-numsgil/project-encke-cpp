#include "core/pch.hpp"

#include "render/renderer.hpp"

#include "core/log.hpp"
#include "render/commands.hpp"
#include "config/render.hpp"
#include "config/render_sizes.hpp"
#include "render/exposure.hpp"
#include "render/instrument_atlas.hpp"
#include "render/scene.hpp"

// The GPU's half of a frame, up to an exposed HDR image: what every view
// shares, then each view's passes. renderer_output.cpp records the rest.
namespace encke
{
    void Renderer::record_instruments(VkCommandBuffer command)
    {
        if (instruments_ == nullptr)
        {
            return;
        }
        instruments_->prepare(command, frame_);

        // Last frame's G-buffer sampled it. Cleared to nothing, so that what
        // is drawn comes out multiplied by its coverage.
        Transition const drawn[]{
            {instrument_image_.handle(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
             VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT},
        };
        barrier(command, drawn);

        VkRenderingAttachmentInfo const colour =
            colour_attachment(instrument_image_.view(), {{0.0f, 0.0f, 0.0f, 0.0f}});
        VkRenderingInfo const rendering{
            .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext                = nullptr,
            .flags                = 0,
            .renderArea           = {.offset = {0, 0},
                                     .extent = {instruments::kAtlasWidth, instruments::kAtlasHeight}},
            .layerCount           = 1,
            .viewMask             = 0,
            .colorAttachmentCount = 1,
            .pColorAttachments    = &colour,
            .pDepthAttachment     = nullptr,
            .pStencilAttachment   = nullptr,
        };
        vkCmdBeginRendering(command, &rendering);
        instruments_->record(command);
        vkCmdEndRendering(command);

        Transition const shown[]{
            {instrument_image_.handle(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
             VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT},
        };
        barrier(command, shown);
    }

    bool Renderer::record(VkCommandBuffer command, VulkanSwapchain const& swapchain,
                          u32 image_index, Scene const& scene, Overlay* overlay)
    {
        VkCommandBufferBeginInfo const begin{
            .sType            = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .pNext            = nullptr,
            .flags            = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            .pInheritanceInfo = nullptr,
        };

        VkResult result = vkBeginCommandBuffer(command, &begin);
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkBeginCommandBuffer", result);
            return false;
        }

        // Each mark() below closes the section since the previous stamp. The
        // G-buffer section also absorbs any wait on the acquire semaphore,
        // which its colour output stage is gated on -- see CLAUDE.md.
        timestamps_.begin(command, frame_);

        // -- 0. uploads ------------------------------------------------------
        // Before every pass, so anything uploaded is readable this frame.
        // Each texture's own barriers end in READ_ONLY_OPTIMAL for the
        // fragment stage, which is where materials are sampled.
        streamer_.record(command);
        timestamps_.mark(command, "uploads");

        // -- 0b. the ship's instruments ---------------------------------------
        // Before anything is bound below, since it binds its own buffers and
        // pipeline.
        record_instruments(command);
        timestamps_.mark(command, "instruments");

        // The main view's, for the passes every view shares: shadows read the
        // shadow matrices, and of its objects what no view changes, their morph
        // and their holes; the LUT builds only the air.
        gpu::Push push = view_push(main_, scene);

        // The pipeline layouts are identical in their set and push ranges, so
        // binding the set once per bind point serves every pipeline after it.
        VkDescriptorSet const set = bindless_.set();
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                gbuffer_pipeline_.layout(), 0, 1, &set, 0, nullptr);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE,
                                lighting_pipeline_.layout(), 0, 1, &set, 0, nullptr);

        // -- 1. shadow maps, 2. the atmosphere's LUTs, when the air changed --
        shadows_.record(command, push, streamer_, frame_);
        atmosphere_.record_luts(command, push);

        timestamps_.mark(command, "shadows");

        // -- 2c. the sensor view, for the view screen ------------------------
        // Its whole frame, tonemapped into the display the main view's
        // G-buffer samples. One section, marked whether or not it is drawn,
        // so the set of sections stays fixed.
        if (sensor_drawn_)
        {
            gpu::Push const sensor = record_view(command, sensor_, scene, false);
            handoff(command, sensor_);

            // Last frame's main G-buffer sampled it.
            Transition const drawn[]{
                {sensor_display_.handle(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT},
            };
            barrier(command, drawn);
            record_tonemap(command, sensor_, sensor, sensor_display_.view());

            Transition const shown[]{
                {sensor_display_.handle(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT},
            };
            barrier(command, shown);
        }
        timestamps_.mark(command, "sensor");

        push = record_view(command, main_, scene, true);
        return finish_main(command, swapchain, image_index, overlay, push);
    }

    gpu::Push Renderer::view_push(RenderView const& view, Scene const& scene) const
    {
        ViewBuffers const& buffers = view.buffers[frame_];
        return gpu::Push{
            .frame              = buffers.frame_handle,
            .objects            = buffers.objects_handle,
            .lights             = buffers.lights_handle,
            .cluster_counts     = cluster_counts_handle_,
            .cluster_lights     = cluster_lights_handle_,
            .gbuffer_albedo     = view.albedo_handle,
            .gbuffer_normal     = view.normal_handle,
            .gbuffer_material   = view.material_handle,
            .gbuffer_depth      = view.depth_handle,
            .hdr_storage        = view.hdr_storage_handle,
            .hdr_sampled        = view.hdr_sampled_handle,
            .plumes             = buffers.plumes_handle,
            .exposure          = exposure_from_ev100(scene.ev100),
            .debug_view         = static_cast<u32>(debug_view_),
            .gbuffer_motion     = view.motion_handle,
            .debug_target       = BindlessSet::kInvalid,
            .ui_transform       = f32vec4{0.0f},
            .ui_texture         = BindlessSet::kInvalid,
            .ui_sampler         = BindlessSet::kInvalid,
            .ui_encode_srgb     = 0,
            .debug_gain         = motion_gain_,
            .shadow_views       = buffers.shadow_views_handle,
            .shadow_matrices    = shadows_.matrices_handle(frame_),
            .shadow_sampler     = shadows_.sampler_handle(),
            .exposure_image     = BindlessSet::kInvalid,
            .exposure_histogram = exposure_histogram_handle_,
            .material_sampler   = streamer_.material_sampler(),
            .tonemap            = static_cast<u32>(tonemap_),
        };
    }

    gpu::Push Renderer::record_view(VkCommandBuffer command, RenderView& view, Scene const& scene, bool timed)
    {
        VkExtent2D const   extent    = view.extent;
        ViewBuffers const& resources = view.buffers[frame_];
        gpu::Push          push      = view_push(view, scene);

        constexpr VkDeviceSize kDrawStride = sizeof(VkDrawIndexedIndirectCommand);
        auto const             mark        = [&](char const* label) {
            if (timed)
            {
                timestamps_.mark(command, label);
            }
        };

        // -- entry -------------------------------------------------------------
        // The targets are single-copy, so each transition's source stage must
        // cover the *previous* frame's reads as well: lighting read the
        // G-buffer in compute, and tonemap read HDR in the fragment stage.
        // UNDEFINED discards the old contents, which every pass then clears.
        {
            constexpr VkPipelineStageFlags2 kWrite = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            constexpr VkAccessFlags2 kWriteAccess  = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            constexpr VkPipelineStageFlags2 kCompute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            constexpr VkPipelineStageFlags2 kDepthTests =
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            constexpr VkAccessFlags2 kDepthWrite = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

            array<Transition, 6> entry{};
            entry[0] = {view.albedo.handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kCompute, 0, kWrite, kWriteAccess};
            entry[1] = {view.normal.handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kCompute, 0, kWrite, kWriteAccess};
            entry[2] = {view.material.handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kCompute, 0, kWrite, kWriteAccess};
            entry[3] = {view.motion.handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kCompute, 0, kWrite, kWriteAccess};
            entry[4] = {view.hdr.handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, kWrite, kWriteAccess};
            // Depth was also read by last frame's tonemap, and tested against by its
            // plumes and debug draw.
            entry[5] = {view.depth.handle(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                        kCompute | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | kDepthTests, 0, kDepthTests,
                        kDepthWrite, VK_IMAGE_ASPECT_DEPTH_BIT};
            barrier(command, entry);
        }

        // Every pass draws from the one geometry pool: vertex and index
        // buffers are command buffer state, not pipeline state.
        streamer_.geometry().bind(command);

        // -- G-buffer ----------------------------------------------------------
        {
            // Linear space-black: empty sky reads as void rather than a debug
            // colour. At daylight exposure it tonemaps to pure black.
            VkRenderingAttachmentInfo const colours[]{
                colour_attachment(view.albedo.view(), {{0.0f, 0.0f, 0.0f, 0.0f}}),
                colour_attachment(view.normal.view(), {{0.5f, 0.5f, 0.0f, 0.0f}}),
                colour_attachment(view.material.view(), {{0.0f, 0.0f, 0.0f, 0.0f}}),
                colour_attachment(view.motion.view(), {{0.0f, 0.0f, 0.0f, 0.0f}}),
                colour_attachment(view.hdr.view(), {{0.0005f, 0.0007f, 0.0012f, 1.0f}}),
            };

            // Lighting reads depth to rebuild positions, so it is kept.
            VkRenderingAttachmentInfo const depth = depth_attachment(view.depth.view());

            VkRenderingInfo const rendering{
                .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
                .pNext                = nullptr,
                .flags                = 0,
                .renderArea           = {.offset = {0, 0}, .extent = extent},
                .layerCount           = 1,
                .viewMask             = 0,
                .colorAttachmentCount = static_cast<u32>(std::size(colours)),
                .pColorAttachments    = colours,
                .pDepthAttachment     = &depth,
                .pStencilAttachment   = nullptr,
            };

            vkCmdBeginRendering(command, &rendering);
            set_viewport(command, extent);
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, gbuffer_pipeline_.handle());
            vkCmdPushConstants(command, gbuffer_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0,
                               sizeof(push), &push);

            if (view.gbuffer_draws > 0)
            {
                vkCmdDrawIndexedIndirect(command, resources.draws.handle(), 0, view.gbuffer_draws,
                                         static_cast<u32>(kDrawStride));
            }

            // Materials with holes, behind whatever solid hides them.
            if (view.cutout_draws > 0)
            {
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, cutout_pipeline_.handle());
                vkCmdDrawIndexedIndirect(command, resources.draws.handle(), view.gbuffer_draws * kDrawStride,
                                         view.cutout_draws, static_cast<u32>(kDrawStride));
            }

            // Last, behind everything already drawn, whose depth rejects
            // most of their pixels before they trace anything.
            if (view.impostor_draws > 0)
            {
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, impostor_pipeline_.handle());
                vkCmdDrawIndexedIndirect(command, resources.draws.handle(),
                                         (view.gbuffer_draws + view.cutout_draws) * kDrawStride,
                                         view.impostor_draws, static_cast<u32>(kDrawStride));
            }

            vkCmdEndRendering(command);
        }

        mark("G-buffer");

        // -- G-buffer -> readable, HDR -> storage ------------------------------
        {
            constexpr VkPipelineStageFlags2 kWrite = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            constexpr VkAccessFlags2 kWriteAccess  = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            constexpr VkPipelineStageFlags2 kCompute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            constexpr VkAccessFlags2 kSampled      = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            constexpr VkImageLayout kReadOnly      = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
            constexpr VkPipelineStageFlags2 kDepthStored = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            constexpr VkAccessFlags2 kDepthWrite = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

            array<Transition, 6> reads{};
            reads[0] = {view.albedo.handle(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kReadOnly,
                        kWrite, kWriteAccess, kCompute, kSampled};
            reads[1] = {view.normal.handle(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kReadOnly,
                        kWrite, kWriteAccess, kCompute, kSampled};
            reads[2] = {view.material.handle(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kReadOnly,
                        kWrite, kWriteAccess, kCompute, kSampled};
            reads[3] = {view.motion.handle(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kReadOnly,
                        kWrite, kWriteAccess, kCompute, kSampled};
            reads[4] = {view.hdr.handle(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_IMAGE_LAYOUT_GENERAL, kWrite, kWriteAccess, kCompute,
                        VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT};
            // Tonemap reads it for where the stars show, and the plumes and the debug
            // draw test against it, read-only.
            reads[5] = {view.depth.handle(), VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, kReadOnly,
                        kDepthStored, kDepthWrite,
                        kCompute | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                            VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                        kSampled | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT};

            // The cluster lists were read by the last view's lighting, this
            // frame's or the last; this build overwrites them. Execution-only
            // for the hazard, but stated as a memory barrier to keep the
            // intent readable.
            VkMemoryBarrier2 const war = compute_to_compute(VK_ACCESS_2_SHADER_STORAGE_READ_BIT,
                                                            VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

            barrier(command, reads, span<VkMemoryBarrier2 const>{&war, 1});
        }

        // -- atmosphere: the ambient, and the sky-view LUT in the air ----------
        atmosphere_.record_sky(command, push, view.sky_view_drawn);

        mark("sky ambient");

        // -- clusters ----------------------------------------------------------
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, cluster_pipeline_.handle());
        vkCmdPushConstants(command, cluster_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0,
                           sizeof(push), &push);
        vkCmdDispatch(command, groups(config::kClusterCount, 64), 1, 1);

        mark("clusters");

        {
            VkMemoryBarrier2 const raw = compute_to_compute(VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                                                            VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
            barrier(command, {}, span<VkMemoryBarrier2 const>{&raw, 1});
        }

        // -- 6. lighting -----------------------------------------------------
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, lighting_pipeline_.handle());
        vkCmdPushConstants(command, lighting_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0,
                           sizeof(push), &push);
        vkCmdDispatch(command, groups(extent.width, 8), groups(extent.height, 8), 1);

        mark("lighting");

        // -- atmosphere --------------------------------------------------------
        atmosphere_.record_apply(command, push, extent);

        mark("atmosphere");

        record_plumes(command, view, push);
        mark("plumes");

        // -- TAA ---------------------------------------------------------------
        // Resolves HDR and the other history into this frame's history, which
        // exposure and tonemap then read in HDR's place. The history written
        // was read two frames ago, by tonemap and exposure, and last frame by
        // the resolve: all its contents are replaced. The one read was left
        // READ_ONLY_OPTIMAL by the frame that wrote it; with no history yet it
        // is never sampled, but it must still be in the layout its descriptor
        // names.
        if (taa_)
        {
            constexpr VkPipelineStageFlags2 kCompute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            constexpr VkPipelineStageFlags2 kReaders = kCompute | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

            u32 const write = view.history_write;
            u32 const read  = write ^ 1u;

            array<Transition, 2> transitions{};
            transitions[0] = Transition{view.history[write].handle(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                                        kReaders, 0, kCompute, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT};
            size_t count = 1;
            if (!view.history_valid)
            {
                transitions[count++] = Transition{view.history[read].handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                                                  VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, kReaders, 0, kCompute,
                                                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
            }
            VkMemoryBarrier2 const lit = compute_to_compute(VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                                                            VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
            barrier(command, span<Transition const>{transitions.data(), count},
                    span<VkMemoryBarrier2 const>{&lit, 1});

            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, taa_pipeline_.handle());
            vkCmdPushConstants(command, taa_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
            vkCmdDispatch(command, groups(extent.width, 8), groups(extent.height, 8), 1);

            push.hdr_storage   = view.history_storage_handles[write];
            push.hdr_sampled   = view.history_sampled_handles[write];
            view.history_valid = true;
        }

        mark("TAA");

        // -- exposure ----------------------------------------------------------
        // The histogram reads the HDR target lighting just wrote, and adds
        // into bins last frame's adapt pass zeroed: one compute-to-compute
        // memory barrier covers both, since its first scope reaches back
        // through earlier submissions. The EV100 image keeps its contents, so
        // after the first frame it comes from READ_ONLY_OPTIMAL, where last
        // frame's tonemap sampled it, not UNDEFINED.
        if (config::render().exposure.automatic)
        {
            VkMemoryBarrier2 const hdr_written = compute_to_compute(
                VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

            Transition const to_storage[]{
                {view.exposure_image.handle(),
                 view.exposure_written ? VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                 VK_IMAGE_LAYOUT_GENERAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, 0,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT},
            };
            barrier(command, to_storage, span<VkMemoryBarrier2 const>{&hdr_written, 1});

            push.exposure_image = view.exposure_storage_handle;

            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, histogram_pipeline_.handle());
            vkCmdPushConstants(command, histogram_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0,
                               sizeof(push), &push);
            vkCmdDispatch(command, groups(extent.width, 16), groups(extent.height, 16), 1);

            VkMemoryBarrier2 const binned = compute_to_compute(
                VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
            barrier(command, {}, span<VkMemoryBarrier2 const>{&binned, 1});

            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, adapt_pipeline_.handle());
            vkCmdDispatch(command, 1, 1, 1);

            // From here on the handle is the sampled view, for tonemap.
            push.exposure_image = view.exposure_sampled_handle;
        }

        mark("exposure");
        return push;
    }

    void Renderer::record_plumes(VkCommandBuffer command, RenderView const& view, gpu::Push const& push)
    {
        // A debug view is no picture to add light to.
        u32 const count = static_cast<u32>(render_list_.plumes.size());
        if (count == 0 || debug_view_ != DebugView::Lit)
        {
            return;
        }

        constexpr VkAccessFlags2 kBlend = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        auto const               hand   = [&](VkPipelineStageFlags2 from, VkAccessFlags2 wrote, VkPipelineStageFlags2 to,
                              VkAccessFlags2 uses) {
            VkMemoryBarrier2 const memory{
                .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                .pNext         = nullptr,
                .srcStageMask  = from,
                .srcAccessMask = wrote,
                .dstStageMask  = to,
                .dstAccessMask = uses,
            };
            barrier(command, {}, span<VkMemoryBarrier2 const>{&memory, 1});
        };
        hand(VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, kBlend);

        VkRenderingAttachmentInfo colour = colour_attachment(view.hdr.view(), {{0.0f, 0.0f, 0.0f, 0.0f}});
        colour.imageLayout               = VK_IMAGE_LAYOUT_GENERAL;
        colour.loadOp                    = VK_ATTACHMENT_LOAD_OP_LOAD;
        VkRenderingInfo const rendering{
            .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext                = nullptr,
            .flags                = 0,
            .renderArea           = {.offset = {0, 0}, .extent = view.extent},
            .layerCount           = 1,
            .viewMask             = 0,
            .colorAttachmentCount = 1,
            .pColorAttachments    = &colour,
            .pDepthAttachment     = nullptr,
            .pStencilAttachment   = nullptr,
        };
        vkCmdBeginRendering(command, &rendering);
        set_viewport(command, view.extent);
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, plume_pipeline_.handle());
        vkCmdPushConstants(command, plume_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
        vkCmdDraw(command, gpu::kPlumeVertices, count, 0, 0);
        vkCmdEndRendering(command);

        hand(VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
             VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    }

    void Renderer::handoff(VkCommandBuffer command, RenderView& view)
    {
        // HDR, the resolved history and the EV100 -> sampled, by tonemap in
        // the fragment stage and, history and EV100, by next frame's
        // resolve in compute.
        array<Transition, 3> transitions{};
        size_t               count = 0;

        transitions[count++] = Transition{view.hdr.handle(), VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
                                          VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
        if (taa_)
        {
            transitions[count++] = Transition{
                view.history[view.history_write].handle(), VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
        }
        if (config::render().exposure.automatic)
        {
            transitions[count++] = Transition{
                view.exposure_image.handle(), VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
            view.exposure_written = true;
        }
        barrier(command, span<Transition const>{transitions.data(), count});
    }

    void Renderer::record_tonemap(VkCommandBuffer command, RenderView const& view, gpu::Push push, VkImageView target)
    {
        VkRenderingAttachmentInfo colour = colour_attachment(target, {{0.0f, 0.0f, 0.0f, 1.0f}});
        // Every pixel is overwritten by the full-screen triangle.
        colour.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;

        VkRenderingInfo const rendering{
            .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext                = nullptr,
            .flags                = 0,
            .renderArea           = {.offset = {0, 0}, .extent = view.extent},
            .layerCount           = 1,
            .viewMask             = 0,
            .colorAttachmentCount = 1,
            .pColorAttachments    = &colour,
            .pDepthAttachment     = nullptr,
            .pStencilAttachment   = nullptr,
        };

        vkCmdBeginRendering(command, &rendering);
        set_viewport(command, view.extent);
        // A pinned EV overrides whatever was metered.
        if (fixed_ev100_.has_value())
        {
            push.exposure       = exposure_from_ev100(*fixed_ev100_);
            push.exposure_image = BindlessSet::kInvalid;
        }

        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, tonemap_pipeline_.handle());
        vkCmdPushConstants(command, tonemap_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
        vkCmdDraw(command, 3, 1, 0, 0);
        vkCmdEndRendering(command);
    }
}
