#include "core/pch.hpp"

#include "render/renderer.hpp"

#include "core/log.hpp"
#include "core/memory.hpp"
#include "render/commands.hpp"
#include "config/render.hpp"
#include "config/render_sizes.hpp"
#include "config/shadow_sizes.hpp"
#include "render/formats.hpp"
#include "render/gpu_types.hpp"
#include "render/instrument_atlas.hpp"
#include "vulkan/allocator.hpp"
#include "vulkan/device.hpp"
#include "vulkan/swapchain.hpp"

#include <chrono>

namespace encke
{
    namespace
    {
        constexpr char const* kDebugImageNames[kDebugWindowCount]{
            "debug: cluster heat", "debug: normals", "debug: motion", "debug: cascades",
        };

        constexpr u64 kNoTimeout = ~0ULL;

        using Clock = std::chrono::steady_clock;
    }

    Renderer::~Renderer()
    {
        shutdown();
    }

    bool Renderer::init(VulkanAllocator const& allocator, VulkanDevice const& device,
                        VulkanSwapchain const& swapchain)
    {
        allocator_ = &allocator;
        device_    = &device;

        if (!bindless_.init(device))
        {
            return false;
        }

        if (!create_targets(swapchain.extent()))
        {
            return false;
        }
        register_targets(true);

        if (!main_.create(allocator, device, bindless_, swapchain.extent()) || !create_sensor(swapchain.format()) ||
            !create_instruments())
        {
            return false;
        }

        if (!create_frame_buffers() || !shadows_.init(allocator, device, bindless_) ||
            !streamer_.init(allocator, device, bindless_, kFramesInFlight) ||
            !atmosphere_.init(allocator, device, bindless_) || !create_pipelines(swapchain.format()))
        {
            return false;
        }

        if (!timestamps_.init(device, kFramesInFlight) || !create_commands())
        {
            return false;
        }

        log::info("renderer: clustered deferred, %ux%ux%u clusters, %u lights/cluster max",
                  config::kClustersX, config::kClustersY, config::kClustersZ, config::kMaxLightsPerCluster);
        log::info("shadows: %u sun cascades at %u^2 to %.0f m, up to %u ships at %u^2 and %u spots at %u^2",
                  config::kCascadeCount, config::kCascadeResolution,
                  static_cast<f64>(config::render().shadows.distance), config::kMaxShadowedShips,
                  config::kShipShadowResolution, config::kMaxShadowedSpots, config::kSpotShadowResolution);

        return on_swapchain_changed(swapchain);
    }

    bool Renderer::create_frame_buffers()
    {
        VkBufferUsageFlags const storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

        if (!cluster_counts_.init_device(*allocator_, *device_, config::kClusterCount * sizeof(u32), storage) ||
            !cluster_lights_.init_device(*allocator_, *device_,
                                         u64{config::kClusterCount} * config::kMaxLightsPerCluster * sizeof(u32),
                                         storage))
        {
            return false;
        }

        // Writable: the cluster pass stores into them. Only compute touches
        // these, which is what makes the writable binding legal.
        cluster_counts_handle_ =
            bindless_.add_writable_buffer(cluster_counts_.handle(), cluster_counts_.size());
        cluster_lights_handle_ =
            bindless_.add_writable_buffer(cluster_lights_.handle(), cluster_lights_.size());

        for (FrameResources& resources : frames_)
        {
            if (!resources.terrain.init_mapped(*allocator_, gpu::kTerrainMaterialCount * sizeof(gpu::TerrainMaterial),
                                               storage))
            {
                return false;
            }
            resources.terrain_handle =
                bindless_.add_storage_buffer(resources.terrain.handle(), resources.terrain.size());

            if (!resources.debug_lines.init_mapped(
                    *allocator_, u64{config::kMaxDebugLines} * 2 * sizeof(gpu::DebugVertex), storage))
            {
                return false;
            }
            resources.debug_lines_handle =
                bindless_.add_storage_buffer(resources.debug_lines.handle(), resources.debug_lines.size());
        }

        // Zeroed once here; after that the adapt pass clears it each frame.
        vector<u32> const empty_histogram(config::kExposureBins, 0u);
        if (!exposure_histogram_.init_device(*allocator_, *device_,
                                             config::kExposureBins * sizeof(u32), storage,
                                             empty_histogram.data()))
        {
            return false;
        }

        exposure_histogram_handle_ =
            bindless_.add_writable_buffer(exposure_histogram_.handle(), exposure_histogram_.size());
        return true;
    }

    bool Renderer::create_pipelines(VkFormat swapchain_format)
    {
        GraphicsPipeline::Config const gbuffer_config{
            .spirv_name         = "gbuffer.spv",
            .colour_formats     = kGBufferFormats,
            .depth_format       = kDepthFormat,
            .bindings           = kVertexBindings,
            .attributes         = kVertexAttributes,
            .cull_mode          = VK_CULL_MODE_BACK_BIT,
            .alpha_blend        = false,
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        GraphicsPipeline::Config const tonemap_config{
            .spirv_name         = "tonemap.spv",
            .colour_formats     = span<VkFormat const>{&swapchain_format, 1},
            .depth_format       = VK_FORMAT_UNDEFINED,
            // Full-screen triangle generated from SV_VertexID.
            .bindings           = {},
            .attributes         = {},
            .cull_mode          = VK_CULL_MODE_NONE,
            .alpha_blend        = false,
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        auto const compute = [&](char const* spirv_name, char const* entry) {
            return ComputePipeline::Config{
                .spirv_name         = spirv_name,
                .entry              = entry,
                .set_layout         = bindless_.layout(),
                .push_constant_size = sizeof(gpu::Push),
            };
        };

        GraphicsPipeline::Config impostor_config = gbuffer_config;
        impostor_config.fragment_entry           = "impostor_main";

        GraphicsPipeline::Config cutout_config = gbuffer_config;
        cutout_config.fragment_entry           = "cutout_main";
        cutout_config.cull_mode                = VK_CULL_MODE_NONE;

        // Over the finished frame: tested against the G-buffer's depth,
        // which neither writes.
        GraphicsPipeline::Config const wire_config{
            .spirv_name         = "debug_draw.spv",
            .vertex_entry       = "wire_vertex",
            .fragment_entry     = "wire_fragment",
            .colour_formats     = span<VkFormat const>{&swapchain_format, 1},
            .depth_format       = kDepthFormat,
            .depth_write        = false,
            .bindings           = kVertexBindings,
            .attributes         = kPositionAttributes,
            .cull_mode          = VK_CULL_MODE_BACK_BIT,
            .polygon_mode       = VK_POLYGON_MODE_LINE,
            .alpha_blend        = false,
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        GraphicsPipeline::Config const line_config{
            .spirv_name         = "debug_draw.spv",
            .vertex_entry       = "line_vertex",
            .fragment_entry     = "line_fragment",
            .colour_formats     = span<VkFormat const>{&swapchain_format, 1},
            .depth_format       = kDepthFormat,
            .depth_write        = false,
            // Ends pulled from the frame's DebugVertex buffer.
            .bindings           = {},
            .attributes         = {},
            .cull_mode          = VK_CULL_MODE_NONE,
            .topology           = VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
            .alpha_blend        = false,
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        // Over lit HDR, where it reads depth itself.
        GraphicsPipeline::Config const plume_config{
            .spirv_name         = "plume.spv",
            .vertex_entry       = "plume_vertex",
            .fragment_entry     = "plume_fragment",
            .colour_formats     = span<VkFormat const>{&kHdrFormat, 1},
            .depth_format       = VK_FORMAT_UNDEFINED,
            .bindings           = {},
            .attributes         = {},
            .cull_mode          = VK_CULL_MODE_NONE,
            .additive           = true,
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        return taa_pipeline_.init(*device_, compute("taa.spv", "compute_main")) &&
               plume_pipeline_.init(*device_, plume_config) &&
               gbuffer_pipeline_.init(*device_, gbuffer_config) &&
               cutout_pipeline_.init(*device_, cutout_config) &&
               impostor_pipeline_.init(*device_, impostor_config) &&
               wire_pipeline_.init(*device_, wire_config) &&
               line_pipeline_.init(*device_, line_config) &&
               tonemap_pipeline_.init(*device_, tonemap_config) &&
               cluster_pipeline_.init(*device_, compute("cluster_build.spv", "compute_main")) &&
               lighting_pipeline_.init(*device_, compute("lighting.spv", "compute_main")) &&
               debug_pipeline_.init(*device_, compute("debug_views.spv", "compute_main")) &&
               histogram_pipeline_.init(*device_, compute("exposure.spv", "histogram_main")) &&
               adapt_pipeline_.init(*device_, compute("exposure.spv", "adapt_main"));
    }

    bool Renderer::create_commands()
    {
        VkDevice const device = device_->handle();

        VkCommandPoolCreateInfo const pool_info{
            .sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
            .pNext            = nullptr,
            .flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            .queueFamilyIndex = *device_->families().graphics,
        };

        VkResult result = vkCreateCommandPool(device, &pool_info,
                                              memory::vulkan_callbacks(), &command_pool_);
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkCreateCommandPool", result);
            return false;
        }

        VkCommandBufferAllocateInfo const alloc_info{
            .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .pNext              = nullptr,
            .commandPool        = command_pool_,
            .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = kFramesInFlight,
        };

        result = vkAllocateCommandBuffers(device, &alloc_info, commands_.data());
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkAllocateCommandBuffers", result);
            return false;
        }

        VkSemaphoreCreateInfo const semaphore_info{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
        };

        // Created signalled so the first wait on each frame slot returns at
        // once instead of deadlocking.
        VkFenceCreateInfo const fence_info{
            .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
            .pNext = nullptr,
            .flags = VK_FENCE_CREATE_SIGNALED_BIT,
        };

        for (u32 index = 0; index < kFramesInFlight; ++index)
        {
            result = vkCreateSemaphore(device, &semaphore_info,
                                       memory::vulkan_callbacks(), &image_available_[index]);
            if (result != VK_SUCCESS)
            {
                log::vk_error("vkCreateSemaphore", result);
                return false;
            }

            result = vkCreateFence(device, &fence_info, memory::vulkan_callbacks(),
                                   &in_flight_[index]);
            if (result != VK_SUCCESS)
            {
                log::vk_error("vkCreateFence", result);
                return false;
            }
        }
        return true;
    }

    bool Renderer::create_targets(VkExtent2D extent)
    {
        for (u32 index = 0; index < kDebugWindowCount; ++index)
        {
            if (!debug_images_[index].init(
                    *allocator_, *device_,
                    {kDebugFormat, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                     VK_IMAGE_ASPECT_COLOR_BIT, kDebugImageNames[index]},
                    extent))
            {
                return false;
            }
        }

        return true;
    }

    void Renderer::register_targets(bool first_time)
    {
        // Sampled reads always happen in READ_ONLY_OPTIMAL and storage access
        // in GENERAL; the descriptor bakes the layout in, so the frame's
        // transitions must land exactly there.
        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;

        for (u32 index = 0; index < kDebugWindowCount; ++index)
        {
            VkImageView const view = debug_images_[index].view();
            if (first_time)
            {
                debug_sampled_handles_[index] = bindless_.add_sampled_image(view, read_only);
                debug_storage_handles_[index] = bindless_.add_storage_image(view);
            }
            else
            {
                bindless_.update_sampled_image(debug_sampled_handles_[index], view, read_only);
                bindless_.update_storage_image(debug_storage_handles_[index], view);
            }
        }
    }

    bool Renderer::create_sensor(VkFormat display_format)
    {
        VkExtent2D const extent{config::kSensorWidth, config::kSensorHeight};
        if (!sensor_.create(*allocator_, *device_, bindless_, extent) ||
            !sensor_display_.init(*allocator_, *device_,
                                  {display_format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                   VK_IMAGE_ASPECT_COLOR_BIT, "sensor display"},
                                  extent))
        {
            return false;
        }
        sensor_display_handle_ = bindless_.add_sampled_image(sensor_display_.view(), VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL);
        return true;
    }

    bool Renderer::create_instruments()
    {
        if (!instrument_image_.init(*allocator_, *device_,
                                    {instruments::kAtlasFormat,
                                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                     VK_IMAGE_ASPECT_COLOR_BIT, "instruments"},
                                    VkExtent2D{instruments::kAtlasWidth, instruments::kAtlasHeight}))
        {
            return false;
        }
        instrument_handle_ = bindless_.add_sampled_image(instrument_image_.view(), VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL);
        return true;
    }

    bool Renderer::on_swapchain_changed(VulkanSwapchain const& swapchain)
    {
        VkExtent2D const extent = swapchain.extent();

        if (!main_.resize(bindless_, extent))
        {
            return false;
        }

        for (Image& image : debug_images_)
        {
            if (!image.resize(extent))
            {
                return false;
            }
        }
        register_targets(false);

        destroy_image_semaphores();

        VkSemaphoreCreateInfo const semaphore_info{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
        };

        render_finished_.resize(swapchain.image_count(), VK_NULL_HANDLE);
        for (VkSemaphore& semaphore : render_finished_)
        {
            VkResult const result = vkCreateSemaphore(device_->handle(), &semaphore_info,
                                                      memory::vulkan_callbacks(), &semaphore);
            if (result != VK_SUCCESS)
            {
                log::vk_error("vkCreateSemaphore", result);
                return false;
            }
        }

        return true;
    }

    FrameResult Renderer::draw(VulkanSwapchain const& swapchain, Scene const& scene,
                               AssetManager& assets, Overlay* overlay)
    {
        VkDevice const device = device_->handle();

        blocked_ms_ = 0.0;
        auto const blocked = [this](auto const& call) {
            auto const start  = Clock::now();
            auto const result = call();
            blocked_ms_ += std::chrono::duration<f64, std::milli>(Clock::now() - start).count();
            return result;
        };

        VkResult result = blocked([&] {
            return vkWaitForFences(device, 1, &in_flight_[frame_], VK_TRUE, kNoTimeout);
        });
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkWaitForFences", result);
            return FrameResult::Error;
        }

        // The fence covers the queries this slot wrote last time round.
        timestamps_.collect(frame_);

        u32 image_index = 0;
        result = blocked([&] {
            return vkAcquireNextImageKHR(device, swapchain.handle(), kNoTimeout,
                                         image_available_[frame_], VK_NULL_HANDLE, &image_index);
        });

        if (result == VK_ERROR_OUT_OF_DATE_KHR)
        {
            return FrameResult::OutOfDate;
        }
        if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
        {
            log::vk_error("vkAcquireNextImageKHR", result);
            return FrameResult::Error;
        }

        // The fence proved this slot's buffers are no longer read by the GPU,
        // so they can be rewritten now. Not before the acquire: a frame that
        // returns OutOfDate reuses this slot.
        streamer_.stream(assets, frame_);
        upload(scene, assets, swapchain.extent(), frames_[frame_]);

        // Only reset once the frame is definitely going to be submitted --
        // returning early after this would leave the fence unsignalled forever.
        vkResetFences(device, 1, &in_flight_[frame_]);

        VkCommandBuffer const command = commands_[frame_];
        vkResetCommandBuffer(command, 0);

        if (!record(command, swapchain, image_index, scene, overlay))
        {
            return FrameResult::Error;
        }

        VkSemaphoreSubmitInfo const wait{
            .sType       = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .pNext       = nullptr,
            .semaphore   = image_available_[frame_],
            .value       = 0,
            .stageMask   = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            .deviceIndex = 0,
        };

        VkSemaphoreSubmitInfo const signal{
            .sType       = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
            .pNext       = nullptr,
            .semaphore   = render_finished_[image_index],
            .value       = 0,
            // ALL_COMMANDS, not ALL_GRAPHICS: the final barrier hands the image
            // to the presentation engine with a NONE destination stage, which
            // ALL_GRAPHICS does not chain from. Sync validation reports that as
            // a PRESENT_AFTER_WRITE hazard.
            .stageMask   = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            .deviceIndex = 0,
        };

        VkCommandBufferSubmitInfo const command_info{
            .sType         = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
            .pNext         = nullptr,
            .commandBuffer = command,
            .deviceMask    = 0,
        };

        VkSubmitInfo2 const submit{
            .sType                    = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
            .pNext                    = nullptr,
            .flags                    = 0,
            .waitSemaphoreInfoCount   = 1,
            .pWaitSemaphoreInfos      = &wait,
            .commandBufferInfoCount   = 1,
            .pCommandBufferInfos      = &command_info,
            .signalSemaphoreInfoCount = 1,
            .pSignalSemaphoreInfos    = &signal,
        };

        result = vkQueueSubmit2(device_->graphics_queue(), 1, &submit, in_flight_[frame_]);
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkQueueSubmit2", result);
            return FrameResult::Error;
        }

        VkSwapchainKHR const chain = swapchain.handle();
        VkPresentInfoKHR const present{
            .sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
            .pNext              = nullptr,
            .waitSemaphoreCount = 1,
            .pWaitSemaphores    = &render_finished_[image_index],
            .swapchainCount     = 1,
            .pSwapchains        = &chain,
            .pImageIndices      = &image_index,
            .pResults           = nullptr,
        };

        // FIFO blocks here, or in the next acquire, once the queue of
        // presentable images is full.
        result = blocked([&] { return vkQueuePresentKHR(device_->present_queue(), &present); });

        frame_ = (frame_ + 1) % kFramesInFlight;

        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
        {
            return FrameResult::OutOfDate;
        }
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkQueuePresentKHR", result);
            return FrameResult::Error;
        }

        return FrameResult::Ok;
    }

    void Renderer::destroy_image_semaphores()
    {
        if (device_ == nullptr)
        {
            return;
        }

        for (VkSemaphore& semaphore : render_finished_)
        {
            if (semaphore != VK_NULL_HANDLE)
            {
                vkDestroySemaphore(device_->handle(), semaphore, memory::vulkan_callbacks());
                semaphore = VK_NULL_HANDLE;
            }
        }

        render_finished_.clear();
    }

    void Renderer::shutdown()
    {
        if (device_ == nullptr)
        {
            return;
        }

        VkDevice const device = device_->handle();

        timestamps_.shutdown();

        gbuffer_pipeline_.shutdown();
        cutout_pipeline_.shutdown();
        impostor_pipeline_.shutdown();
        tonemap_pipeline_.shutdown();
        wire_pipeline_.shutdown();
        line_pipeline_.shutdown();
        plume_pipeline_.shutdown();
        cluster_pipeline_.shutdown();
        lighting_pipeline_.shutdown();
        debug_pipeline_.shutdown();
        histogram_pipeline_.shutdown();
        adapt_pipeline_.shutdown();
        taa_pipeline_.shutdown();

        atmosphere_.shutdown();
        streamer_.shutdown();
        shadows_.shutdown();

        exposure_histogram_.shutdown();
        capture_buffer_.shutdown();

        for (FrameResources& resources : frames_)
        {
            resources.terrain.shutdown();
            resources.debug_lines.shutdown();
        }

        cluster_counts_.shutdown();
        cluster_lights_.shutdown();

        main_.shutdown();
        sensor_.shutdown();
        sensor_display_.shutdown();
        instrument_image_.shutdown();

        for (Image& image : debug_images_)
        {
            image.shutdown();
        }

        bindless_.shutdown();

        destroy_image_semaphores();

        for (u32 index = 0; index < kFramesInFlight; ++index)
        {
            if (image_available_[index] != VK_NULL_HANDLE)
            {
                vkDestroySemaphore(device, image_available_[index], memory::vulkan_callbacks());
                image_available_[index] = VK_NULL_HANDLE;
            }

            if (in_flight_[index] != VK_NULL_HANDLE)
            {
                vkDestroyFence(device, in_flight_[index], memory::vulkan_callbacks());
                in_flight_[index] = VK_NULL_HANDLE;
            }
        }

        if (command_pool_ != VK_NULL_HANDLE)
        {
            vkDestroyCommandPool(device, command_pool_, memory::vulkan_callbacks());
            command_pool_ = VK_NULL_HANDLE;
        }

        device_    = nullptr;
        allocator_ = nullptr;
    }
}
