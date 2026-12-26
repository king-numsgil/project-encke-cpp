#include "core/pch.hpp"

#include "render/renderer.hpp"

#include "core/log.hpp"
#include "render/commands.hpp"
#include "vulkan/swapchain.hpp"

// The main view's frame from its HDR image to the swapchain: debug views,
// tonemap, debug draw, the overlay, and the copy a capture asked for.
namespace encke
{
    bool Renderer::finish_main(VkCommandBuffer command, VulkanSwapchain const& swapchain, u32 image_index,
                               Overlay* overlay, gpu::Push push)
    {
        VkExtent2D const   extent    = main_.extent;
        ViewBuffers const& resources = main_.buffers[frame_];

        constexpr VkDeviceSize kDrawStride = sizeof(VkDrawIndexedIndirectCommand);

        // -- 8. debug visualisations -----------------------------------------
        // Only for open windows. The inputs -- G-buffer, depth, cluster counts
        // -- were already made visible to compute for lighting. The images
        // themselves were sampled by last frame's UI, so the write here waits
        // on the fragment stage; UNDEFINED is fine because every pixel is
        // rewritten.
        {
            array<Transition, kDebugWindowCount> to_storage{};
            size_t                               count = 0;
            for (u32 index = 0; index < kDebugWindowCount; ++index)
            {
                if (debug_open_[index])
                {
                    to_storage[count++] = Transition{
                        debug_images_[index].handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT};
                }
            }

            if (count > 0)
            {
                barrier(command, span<Transition const>{to_storage.data(), count});

                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, debug_pipeline_.handle());
                for (u32 index = 0; index < kDebugWindowCount; ++index)
                {
                    if (!debug_open_[index])
                    {
                        continue;
                    }

                    push.debug_view   = kFirstDebugWindowView + index;
                    push.debug_target = debug_storage_handles_[index];
                    vkCmdPushConstants(command, debug_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0,
                                       sizeof(push), &push);
                    vkCmdDispatch(command, groups(extent.width, 8), groups(extent.height, 8), 1);
                }

                // Restored: tonemap and later passes read debug_view too.
                push.debug_view = static_cast<u32>(debug_view_);
            }
        }

        // Stamped even when no window is open, so the set of sections is
        // fixed and the stats history does not reset on every toggle.
        timestamps_.mark(command, "debug views");

        // -- 9. HDR, exposure and debug images -> sampled, swapchain -> attachment
        handoff(command, main_);
        {
            // Filled by assignment: a std::array brace-initialised with only
            // some of its elements draws GCC's -Wmissing-braces.
            array<Transition, 1 + kDebugWindowCount> handoff{};

            // The acquire semaphore is waited on at COLOR_ATTACHMENT_OUTPUT,
            // so the transition has to chain from that stage -- TOP_OF_PIPE
            // would let it run before the image is actually available.
            handoff[0] = Transition{swapchain.image(image_index), VK_IMAGE_LAYOUT_UNDEFINED,
                                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
                                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};
            size_t count = 1;

            // The UI samples these in the overlay pass. A closed window's
            // image is left alone; nothing reads it.
            for (u32 index = 0; index < kDebugWindowCount; ++index)
            {
                if (debug_open_[index])
                {
                    handoff[count++] = Transition{
                        debug_images_[index].handle(), VK_IMAGE_LAYOUT_GENERAL,
                        VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                        VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
                }
            }

            barrier(command, span<Transition const>{handoff.data(), count});
        }

        // -- 10. tonemap -----------------------------------------------------
        record_tonemap(command, main_, push, swapchain.view(image_index));

        timestamps_.mark(command, "tonemap");

        // -- 10b. debug draw -------------------------------------------------
        // Over what tonemap stored, or over a dark ground for the wireframe
        // alone; depth-tested against the G-buffer's depth, read-only in
        // READ_ONLY_OPTIMAL, where compute already reads it. Marked every
        // frame, like the debug views, so the stats keep their history.
        if (wireframe_ != Wireframe::Off || debug_vertices_ > 0)
        {
            constexpr VkPipelineStageFlags2 kOutput = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

            Transition const reload[]{
                {swapchain.image(image_index), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kOutput,
                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, kOutput,
                 VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT},
            };
            barrier(command, reload);

            // Dark blue-grey, linear: the wires read against it where the
            // sky would be.
            VkRenderingAttachmentInfo colour =
                colour_attachment(swapchain.view(image_index), {{0.004f, 0.005f, 0.008f, 1.0f}});
            colour.loadOp = wireframe_ == Wireframe::Only ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;

            VkRenderingAttachmentInfo depth = depth_attachment(main_.depth.view());
            depth.imageLayout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
            depth.loadOp      = VK_ATTACHMENT_LOAD_OP_LOAD;
            depth.storeOp     = VK_ATTACHMENT_STORE_OP_NONE;

            VkRenderingInfo const rendering{
                .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
                .pNext                = nullptr,
                .flags                = 0,
                .renderArea           = {.offset = {0, 0}, .extent = extent},
                .layerCount           = 1,
                .viewMask             = 0,
                .colorAttachmentCount = 1,
                .pColorAttachments    = &colour,
                .pDepthAttachment     = &depth,
                .pStencilAttachment   = nullptr,
            };

            vkCmdBeginRendering(command, &rendering);
            set_viewport(command, extent);

            // The G-buffer's own draws, impostors left out: their mesh is a
            // proxy sphere, not the surface they trace.
            u32 const drawn = main_.gbuffer_draws + main_.cutout_draws;
            if (wireframe_ != Wireframe::Off && drawn > 0)
            {
                streamer_.geometry().bind(command);
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, wire_pipeline_.handle());
                vkCmdPushConstants(command, wire_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
                vkCmdDrawIndexedIndirect(command, resources.draws.handle(), 0, drawn,
                                         static_cast<u32>(kDrawStride));
            }

            if (debug_vertices_ > 0)
            {
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, line_pipeline_.handle());
                vkCmdPushConstants(command, line_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
                vkCmdDraw(command, debug_vertices_, 1, 0, 0);
            }

            vkCmdEndRendering(command);
        }

        timestamps_.mark(command, "debug draw");

        // -- 11. overlay -----------------------------------------------------
        // A separate rendering scope because it may write through a different
        // view: UNORM over the same sRGB image, so the UI can blend in the
        // space it was designed in. Loading what tonemap stored is a read of
        // the same attachment memory, so its writes must be made visible first.
        if (overlay != nullptr)
        {
            // Texture uploads and vertex data; must precede the scope.
            overlay->prepare(command, frame_);
        }

        {
            constexpr VkPipelineStageFlags2 kOutput = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

            Transition const reload[]{
                {swapchain.image(image_index), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kOutput,
                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, kOutput,
                 VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT},
            };
            barrier(command, reload);

            VkRenderingAttachmentInfo colour =
                colour_attachment(swapchain.ui_view(image_index), {{0.0f, 0.0f, 0.0f, 1.0f}});
            colour.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;

            VkRenderingInfo const rendering{
                .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
                .pNext                = nullptr,
                .flags                = 0,
                .renderArea           = {.offset = {0, 0}, .extent = extent},
                .layerCount           = 1,
                .viewMask             = 0,
                .colorAttachmentCount = 1,
                .pColorAttachments    = &colour,
                .pDepthAttachment     = nullptr,
                .pStencilAttachment   = nullptr,
            };

            vkCmdBeginRendering(command, &rendering);
            if (overlay != nullptr)
            {
                overlay->record(command);
            }
            vkCmdEndRendering(command);
        }

        timestamps_.mark(command, "UI");

        // -- 12. capture, when asked for ------------------------------------
        // Detours the image through TRANSFER_SRC and copies it out whole; the
        // present transition below then starts from there.
        VkImageLayout ready_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        VkPipelineStageFlags2 ready_stage  = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkAccessFlags2        ready_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;

        if (capture_requested_ && swapchain.readable())
        {
            capture_requested_ = false;

            VkDeviceSize const bytes = VkDeviceSize{extent.width} * extent.height * 4u;
            if (capture_buffer_.size() < bytes)
            {
                capture_buffer_.shutdown();
                if (!capture_buffer_.init_mapped(*allocator_, bytes,
                                                 VK_BUFFER_USAGE_TRANSFER_DST_BIT))
                {
                    return false;
                }
            }

            VkImage const target = swapchain.image(image_index);

            Transition const to_copy[]{
                {target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                 VK_ACCESS_2_TRANSFER_READ_BIT},
            };
            barrier(command, to_copy);

            VkBufferImageCopy const region{
                .bufferOffset      = 0,
                .bufferRowLength   = 0,
                .bufferImageHeight = 0,
                .imageSubresource  = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                .imageOffset       = {0, 0, 0},
                .imageExtent       = {extent.width, extent.height, 1},
            };
            vkCmdCopyImageToBuffer(command, target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   capture_buffer_.handle(), 1, &region);

            // The host reads it after the fence, which makes device writes
            // available; this makes them visible to the host domain.
            VkMemoryBarrier2 const to_host{
                .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                .pNext         = nullptr,
                .srcStageMask  = VK_PIPELINE_STAGE_2_COPY_BIT,
                .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                .dstStageMask  = VK_PIPELINE_STAGE_2_HOST_BIT,
                .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT,
            };
            barrier(command, {}, span<VkMemoryBarrier2 const>{&to_host, 1});

            capture_.width    = extent.width;
            capture_.height   = extent.height;
            capture_.format   = swapchain.format();
            capture_recorded_ = true;

            ready_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            ready_stage  = VK_PIPELINE_STAGE_2_COPY_BIT;
            ready_access = 0;
        }

        // -- 13. present -----------------------------------------------------
        {
            Transition const present[]{
                {swapchain.image(image_index), ready_layout, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                 ready_stage, ready_access, VK_PIPELINE_STAGE_2_NONE, 0},
            };
            barrier(command, present);
        }

        VkResult const result = vkEndCommandBuffer(command);
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkEndCommandBuffer", result);
            return false;
        }

        return true;
    }

    optional<Renderer::Capture> Renderer::take_capture()
    {
        if (!capture_recorded_)
        {
            return nullopt;
        }
        capture_recorded_ = false;

        Capture capture = capture_;
        size_t const bytes = size_t{capture.width} * capture.height * 4u;
        auto const*  source = static_cast<u8 const*>(capture_buffer_.mapped());
        capture.pixels.assign(source, source + bytes);
        return capture;
    }
}
