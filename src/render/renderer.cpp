#include "core/pch.hpp"

#include "render/renderer.hpp"

#include "core/log.hpp"
#include "core/memory.hpp"
#include "render/config.hpp"
#include "render/gpu_types.hpp"
#include "render/instrument_atlas.hpp"
#include "render/scene.hpp"
#include "vulkan/allocator.hpp"
#include "vulkan/context.hpp"
#include "vulkan/device.hpp"
#include "vulkan/swapchain.hpp"

#include <chrono>
#include <cmath>
#include <cstring>

namespace encke
{
    namespace
    {
        // -- G-buffer layout ----------------------------------------------------
        // Mirrored by the SV_Target order in shaders/gbuffer.slang.

        constexpr VkFormat kAlbedoFormat   = VK_FORMAT_R8G8B8A8_SRGB;       // albedo | ao
        constexpr VkFormat kNormalFormat   = VK_FORMAT_R16G16_UNORM;        // octahedral
        constexpr VkFormat kMaterialFormat = VK_FORMAT_R8G8_UNORM;          // rough | metal
        constexpr VkFormat kMotionFormat   = VK_FORMAT_R16G16_SFLOAT;       // uv prev - cur
        constexpr VkFormat kHdrFormat      = VK_FORMAT_R16G16B16A16_SFLOAT; // light accum

        // Visualisations: storage-writable (no sRGB format is), and linear, as
        // the UI expects every texture it samples to be.
        constexpr VkFormat kDebugFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

        constexpr char const* kDebugImageNames[kDebugWindowCount]{
            "debug: cluster heat", "debug: normals", "debug: motion", "debug: cascades",
        };

        constexpr VkFormat kGBufferFormats[]{
            kAlbedoFormat, kNormalFormat, kMaterialFormat, kMotionFormat, kHdrFormat,
        };

        // Reversed-Z. Near maps to 1.0, infinity to 0.0; clear to the far
        // value and test GREATER. See CLAUDE.md -- all four must agree.
        constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;
        constexpr f32      kClearDepth  = 0.0f;

        // Shadow maps are reversed-Z too, on the same format and clear.
        constexpr VkFormat kShadowFormat = VK_FORMAT_D32_SFLOAT;

        using config::kClusterCount;
        using config::kClusterFar;
        using config::kClusterNear;
        using config::kClustersX;
        using config::kClustersY;
        using config::kClustersZ;
        using config::kMaxLights;
        using config::kMaxLightsPerCluster;
        using config::kMaxObjects;
        using config::kShadowViewCount;

        constexpr u64 kNoTimeout = ~0ULL;

        using Clock = std::chrono::steady_clock;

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

        // One vkCmdPipelineBarrier2 for a batch of image transitions and
        // optional global memory barriers.
        void barrier(VkCommandBuffer command, span<Transition const> transitions,
                     span<VkMemoryBarrier2 const> memory = {})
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

        // 1 / (1.2 * 2^EV100): the saturation-based exposure for a camera set
        // to that EV at ISO 100.
        // The Halton sequence's `index`th point in `base`, in [0, 1).
        f64 halton(u32 index, u32 base)
        {
            f64 result   = 0.0;
            f64 fraction = 1.0;
            while (index > 0)
            {
                fraction /= static_cast<f64>(base);
                result += fraction * static_cast<f64>(index % base);
                index /= base;
            }
            return result;
        }

        f32 exposure_from_ev100(f32 ev100)
        {
            return 1.0f / (1.2f * std::exp2(ev100));
        }

        // The sensor as the view screens need it: at the sensor, looking
        // along the middle of what they show in its frame, and wide enough
        // through a projection of `aspect` for every direction any of them
        // shows. In that frame +X is the viewer's left and +Z ahead; the
        // camera looks down its -Z with +X to the right, so it is the frame
        // turned half round +Y after pitching up to the middle elevation.
        // `screens` is not empty.
        CameraView sensor_camera(SensorFeed const& feed, span<ViewScreen const> screens, f64 aspect)
        {
            constexpr f64 kPi = 3.14159265358979323846;

            f64 low  = screens.front().elevation_low;
            f64 high = screens.front().elevation_high;
            for (ViewScreen const& screen : screens)
            {
                low  = std::min(low, screen.elevation_low);
                high = std::max(high, screen.elevation_high);
            }
            f64 const     pitch = 0.5 * (low + high);
            f64quat const turn  = glm::angleAxis(kPi, f64vec3{0.0, 1.0, 0.0}) *
                                 glm::angleAxis(pitch, f64vec3{1.0, 0.0, 0.0});
            f64quat const into_camera = glm::inverse(turn);

            // A screen's edges bound what it shows, so the widest tangents
            // through the camera are found along them.
            constexpr u32 kSteps = 32;
            f64vec2       reach{0.0};
            auto const    widen = [&](f64 azimuth, f64 elevation) {
                f64vec3 const d{std::sin(azimuth) * std::cos(elevation), std::sin(elevation),
                                std::cos(azimuth) * std::cos(elevation)};
                f64vec3 const c = into_camera * d;
                reach = glm::max(reach, glm::abs(f64vec2{c.x, c.y} / -c.z));
            };
            for (ViewScreen const& screen : screens)
            {
                for (u32 step = 0; step <= kSteps; ++step)
                {
                    f64 const t         = static_cast<f64>(step) / static_cast<f64>(kSteps);
                    f64 const azimuth   = screen.azimuth * (1.0 - 2.0 * t);
                    f64 const elevation = screen.elevation_low + (screen.elevation_high - screen.elevation_low) * t;
                    widen(azimuth, screen.elevation_low);
                    widen(azimuth, screen.elevation_high);
                    widen(screen.azimuth, elevation);
                    widen(-screen.azimuth, elevation);
                }
            }
            f64 const vertical = std::max(reach.y, reach.x / aspect);

            return CameraView{
                .position    = feed.position,
                .orientation = feed.rotation * turn,
                .lens        = Camera{.vertical_fov = 2.0 * std::atan(vertical), .near_plane = feed.lens.near_plane},
            };
        }

        // One mesh, one instance: `instance` reaches the shader as
        // SV_VulkanInstanceID and says which object, or matrix, it is.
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

        u32 groups(u32 items, u32 per_group)
        {
            return (items + per_group - 1) / per_group;
        }

        constexpr VkVertexInputBindingDescription kVertexBindings[]{
            {.binding = 0, .stride = sizeof(Vertex), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX},
        };

        constexpr VkVertexInputAttributeDescription kVertexAttributes[]{
            {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
             .offset = offsetof(Vertex, position)},
            {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
             .offset = offsetof(Vertex, normal)},
            {.location = 2, .binding = 0, .format = VK_FORMAT_R32G32B32A32_SFLOAT,
             .offset = offsetof(Vertex, tangent)},
            {.location = 3, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT,
             .offset = offsetof(Vertex, uv)},
        };

        // The shadow pass reads position only, from the same vertex buffers.
        constexpr VkVertexInputAttributeDescription kShadowAttributes[]{
            {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
             .offset = offsetof(Vertex, position)},
        };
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

        main_.name = "main";
        if (!create_view(main_, swapchain.extent()) || !create_sensor(swapchain.format()) || !create_instruments())
        {
            return false;
        }

        VkBufferUsageFlags const storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

        if (!cluster_counts_.init_device(allocator, device, kClusterCount * sizeof(u32), storage) ||
            !cluster_lights_.init_device(allocator, device,
                                         u64{kClusterCount} * kMaxLightsPerCluster * sizeof(u32),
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
            if (!resources.shadow_matrices.init_mapped(
                    allocator, u64{kShadowViewCount} * kMaxObjects * sizeof(f32mat4), storage) ||
                !resources.shadow_draws.init_mapped(
                    allocator, u64{kShadowViewCount} * kMaxObjects * sizeof(VkDrawIndexedIndirectCommand),
                    VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT))
            {
                return false;
            }

            resources.shadow_matrices_handle = bindless_.add_storage_buffer(
                resources.shadow_matrices.handle(), resources.shadow_matrices.size());

            if (!resources.terrain.init_mapped(allocator, gpu::kTerrainMaterialCount * sizeof(gpu::TerrainMaterial),
                                               storage))
            {
                return false;
            }
            resources.terrain_handle =
                bindless_.add_storage_buffer(resources.terrain.handle(), resources.terrain.size());

            if (!resources.debug_lines.init_mapped(
                    allocator, u64{config::kMaxDebugLines} * 2 * sizeof(gpu::DebugVertex), storage))
            {
                return false;
            }
            resources.debug_lines_handle =
                bindless_.add_storage_buffer(resources.debug_lines.handle(), resources.debug_lines.size());
        }

        if (!create_shadow_maps())
        {
            return false;
        }

        // Zeroed once here; after that the adapt pass clears it each frame.
        vector<u32> const empty_histogram(config::kExposureBins, 0u);
        if (!exposure_histogram_.init_device(allocator, device,
                                             config::kExposureBins * sizeof(u32), storage,
                                             empty_histogram.data()))
        {
            return false;
        }

        exposure_histogram_handle_ =
            bindless_.add_writable_buffer(exposure_histogram_.handle(), exposure_histogram_.size());

        if (!geometry_.init(allocator, device, config::kGeometryVertexCapacity,
                            config::kGeometryIndexCapacity, kFramesInFlight))
        {
            return false;
        }
        terrain_vertices_handle_ =
            bindless_.add_storage_buffer(geometry_.terrain_buffer().handle(), geometry_.terrain_buffer().size());

        if (!create_material_resources() || !create_atmosphere_resources())
        {
            return false;
        }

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

        VkFormat const swapchain_format = swapchain.format();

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

        // Depth only. Clamped, so cascade casters nearer the sun than the near
        // plane flatten onto it and still cast; biased per pass.
        GraphicsPipeline::Config const shadow_config{
            .spirv_name         = "shadow_depth.spv",
            .fragment_entry     = nullptr,
            .colour_formats     = {},
            .depth_format       = kShadowFormat,
            .bindings           = kVertexBindings,
            .attributes         = kShadowAttributes,
            .cull_mode          = VK_CULL_MODE_BACK_BIT,
            .depth_clamp        = true,
            .depth_bias         = true,
            .alpha_blend        = false,
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        ComputePipeline::Config const cluster_config{
            .spirv_name         = "cluster_build.spv",
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        ComputePipeline::Config const lighting_config{
            .spirv_name         = "lighting.spv",
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        ComputePipeline::Config const debug_config{
            .spirv_name         = "debug_views.spv",
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        ComputePipeline::Config const histogram_config{
            .spirv_name         = "exposure.spv",
            .entry              = "histogram_main",
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        ComputePipeline::Config const adapt_config{
            .spirv_name         = "exposure.spv",
            .entry              = "adapt_main",
            .set_layout         = bindless_.layout(),
            .push_constant_size = sizeof(gpu::Push),
        };

        auto const atmosphere_config = [&](char const* entry) {
            return ComputePipeline::Config{
                .spirv_name         = "atmosphere.spv",
                .entry              = entry,
                .set_layout         = bindless_.layout(),
                .push_constant_size = sizeof(gpu::Push),
            };
        };

        if (!transmittance_pipeline_.init(device, atmosphere_config("transmittance_main")) ||
            !multiscatter_pipeline_.init(device, atmosphere_config("multiscatter_main")) ||
            !sky_ambient_pipeline_.init(device, atmosphere_config("ambient_main")) ||
            !sky_view_pipeline_.init(device, atmosphere_config("sky_view_main")) ||
            !taa_pipeline_.init(device, ComputePipeline::Config{
                                            .spirv_name         = "taa.spv",
                                            .entry              = "compute_main",
                                            .set_layout         = bindless_.layout(),
                                            .push_constant_size = sizeof(gpu::Push),
                                        }) ||
            !atmosphere_pipeline_.init(device, atmosphere_config("apply_main")))
        {
            return false;
        }

        GraphicsPipeline::Config impostor_config = gbuffer_config;
        impostor_config.fragment_entry           = "impostor_main";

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
            .attributes         = kShadowAttributes,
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

        if (!gbuffer_pipeline_.init(device, gbuffer_config) ||
            !impostor_pipeline_.init(device, impostor_config) ||
            !wire_pipeline_.init(device, wire_config) ||
            !line_pipeline_.init(device, line_config) ||
            !shadow_pipeline_.init(device, shadow_config) ||
            !tonemap_pipeline_.init(device, tonemap_config) ||
            !cluster_pipeline_.init(device, cluster_config) ||
            !lighting_pipeline_.init(device, lighting_config) ||
            !debug_pipeline_.init(device, debug_config) ||
            !histogram_pipeline_.init(device, histogram_config) ||
            !adapt_pipeline_.init(device, adapt_config))
        {
            return false;
        }

        if (!timestamps_.init(device, kFramesInFlight))
        {
            return false;
        }

        VkCommandPoolCreateInfo const pool_info{
            .sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
            .pNext            = nullptr,
            .flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            .queueFamilyIndex = *device.families().graphics,
        };

        VkResult result = vkCreateCommandPool(device.handle(), &pool_info,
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

        result = vkAllocateCommandBuffers(device.handle(), &alloc_info, commands_.data());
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
            result = vkCreateSemaphore(device.handle(), &semaphore_info,
                                       memory::vulkan_callbacks(), &image_available_[index]);
            if (result != VK_SUCCESS)
            {
                log::vk_error("vkCreateSemaphore", result);
                return false;
            }

            result = vkCreateFence(device.handle(), &fence_info, memory::vulkan_callbacks(),
                                   &in_flight_[index]);
            if (result != VK_SUCCESS)
            {
                log::vk_error("vkCreateFence", result);
                return false;
            }
        }

        log::info("renderer: clustered deferred, %ux%ux%u clusters, %u lights/cluster max",
                  kClustersX, kClustersY, kClustersZ, kMaxLightsPerCluster);
        log::info("shadows: %u sun cascades at %u^2 to %.0f m, up to %u spots at %u^2",
                  config::kCascadeCount, config::kCascadeResolution,
                  static_cast<f64>(config::kShadowDistance), config::kMaxShadowedSpots,
                  config::kSpotShadowResolution);

        return on_swapchain_changed(swapchain);
    }

    bool Renderer::create_shadow_maps()
    {
        for (u32 index = 0; index < kShadowViewCount; ++index)
        {
            bool const cascade = index < config::kCascadeCount;
            u32 const  size    = cascade ? config::kCascadeResolution : config::kSpotShadowResolution;

            if (!shadow_maps_[index].init(
                    *allocator_, *device_,
                    {kShadowFormat,
                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                     VK_IMAGE_ASPECT_DEPTH_BIT, cascade ? "shadow cascade" : "shadow spot"},
                    VkExtent2D{size, size}))
            {
                return false;
            }

            shadow_map_handles_[index] =
                bindless_.add_sampled_image(shadow_maps_[index].view(),
                                            VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL);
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

        VkResult const result = vkCreateSampler(device_->handle(), &info,
                                                memory::vulkan_callbacks(), &shadow_sampler_);
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkCreateSampler (shadow)", result);
            return false;
        }
        shadow_sampler_handle_ = bindless_.add_sampler(shadow_sampler_);

        return true;
    }

    bool Renderer::create_material_resources()
    {
        // Trilinear and anisotropic, repeating: surface textures seen at
        // grazing angles across the ground would blur to mush without it.
        VkSamplerCreateInfo const info{
            .sType                   = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .pNext                   = nullptr,
            .flags                   = 0,
            .magFilter               = VK_FILTER_LINEAR,
            .minFilter               = VK_FILTER_LINEAR,
            .mipmapMode              = VK_SAMPLER_MIPMAP_MODE_LINEAR,
            .addressModeU            = VK_SAMPLER_ADDRESS_MODE_REPEAT,
            .addressModeV            = VK_SAMPLER_ADDRESS_MODE_REPEAT,
            .addressModeW            = VK_SAMPLER_ADDRESS_MODE_REPEAT,
            .mipLodBias              = 0.0f,
            .anisotropyEnable        = VK_TRUE,
            .maxAnisotropy           = std::min(config::kMaxAnisotropy,
                                                device_->properties().limits.maxSamplerAnisotropy),
            .compareEnable           = VK_FALSE,
            .compareOp               = VK_COMPARE_OP_ALWAYS,
            .minLod                  = 0.0f,
            .maxLod                  = VK_LOD_CLAMP_NONE,
            .borderColor             = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
            .unnormalizedCoordinates = VK_FALSE,
        };

        VkResult const result = vkCreateSampler(device_->handle(), &info,
                                                memory::vulkan_callbacks(), &material_sampler_);
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkCreateSampler (material)", result);
            return false;
        }
        material_sampler_handle_ = bindless_.add_sampler(material_sampler_);

        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;

        array<u8, 4> const white{{255, 255, 255, 255}};
        if (!white_srgb_.init(*allocator_, *device_, {VK_FORMAT_R8G8B8A8_SRGB, "white srgb"}, 1, 1,
                              white) ||
            !white_unorm_.init(*allocator_, *device_, {VK_FORMAT_R8G8B8A8_UNORM, "white unorm"}, 1,
                               1, white))
        {
            return false;
        }
        white_srgb_handle_  = bindless_.add_sampled_image(white_srgb_.view(), read_only);
        white_unorm_handle_ = bindless_.add_sampled_image(white_unorm_.view(), read_only);

        return staging_.init(*allocator_, config::kStagingBytesPerFrame, kFramesInFlight);
    }

    bool Renderer::create_atmosphere_resources()
    {
        // Linear and clamped: LUT coordinates run 0 to 1 and must not wrap.
        VkSamplerCreateInfo const info{
            .sType                   = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .pNext                   = nullptr,
            .flags                   = 0,
            .magFilter               = VK_FILTER_LINEAR,
            .minFilter               = VK_FILTER_LINEAR,
            .mipmapMode              = VK_SAMPLER_MIPMAP_MODE_NEAREST,
            .addressModeU            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeV            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeW            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .mipLodBias              = 0.0f,
            .anisotropyEnable        = VK_FALSE,
            .maxAnisotropy           = 1.0f,
            .compareEnable           = VK_FALSE,
            .compareOp               = VK_COMPARE_OP_ALWAYS,
            .minLod                  = 0.0f,
            .maxLod                  = 0.0f,
            .borderColor             = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
            .unnormalizedCoordinates = VK_FALSE,
        };

        VkResult const result = vkCreateSampler(device_->handle(), &info, memory::vulkan_callbacks(), &lut_sampler_);
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkCreateSampler (atmosphere LUTs)", result);
            return false;
        }
        lut_sampler_handle_ = bindless_.add_sampler(lut_sampler_);

        VkImageUsageFlags const usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        if (!transmittance_lut_.init(*allocator_, *device_,
                                     {VK_FORMAT_R16G16B16A16_SFLOAT, usage, VK_IMAGE_ASPECT_COLOR_BIT,
                                      "transmittance LUT"},
                                     VkExtent2D{config::kTransmittanceLutWidth, config::kTransmittanceLutHeight}) ||
            !multiscatter_lut_.init(*allocator_, *device_,
                                    {VK_FORMAT_R16G16B16A16_SFLOAT, usage, VK_IMAGE_ASPECT_COLOR_BIT,
                                     "multiple scattering LUT"},
                                    VkExtent2D{config::kMultiscatterLutSize, config::kMultiscatterLutSize}) ||
            !sky_view_lut_.init(*allocator_, *device_,
                                {VK_FORMAT_R16G16B16A16_SFLOAT, usage, VK_IMAGE_ASPECT_COLOR_BIT, "sky-view LUT"},
                                VkExtent2D{config::kSkyViewLutWidth, config::kSkyViewLutHeight}) ||
            !atmosphere_ambient_.init_device(*allocator_, *device_, 2 * sizeof(f32vec4),
                                             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT))
        {
            return false;
        }

        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
        transmittance_storage_handle_ = bindless_.add_storage_image(transmittance_lut_.view());
        transmittance_sampled_handle_ = bindless_.add_sampled_image(transmittance_lut_.view(), read_only);
        multiscatter_storage_handle_  = bindless_.add_storage_image(multiscatter_lut_.view());
        multiscatter_sampled_handle_  = bindless_.add_sampled_image(multiscatter_lut_.view(), read_only);
        sky_view_storage_handle_      = bindless_.add_storage_image(sky_view_lut_.view());
        sky_view_sampled_handle_      = bindless_.add_sampled_image(sky_view_lut_.view(), read_only);
        atmosphere_ambient_handle_ =
            bindless_.add_writable_buffer(atmosphere_ambient_.handle(), atmosphere_ambient_.size());
        return true;
    }

    void Renderer::take_assets(AssetManager& assets)
    {
        // Releases before additions: a released slot may be reused by a mesh
        // added in the same frame, which would overwrite what it points at.
        // The pool ids are only handed back after this frame's stage(); see
        // release_meshes().
        for (MeshHandle const released : assets.take_released_meshes())
        {
            if (released.index < meshes_.size())
            {
                MeshSlot& slot = meshes_[released.index];
                if (slot.taken && slot.generation == released.generation)
                {
                    released_pool_ids_.push_back(slot.pool);
                    slot.taken = false;
                }
            }
        }

        // Into the pool at once: add() only reserves and queues, and stage()
        // uploads within the budget from this frame on.
        for (AssetManager::ReadyMesh& ready : assets.take_ready_meshes())
        {
            optional<u32> const pool = geometry_.add(ready.data.vertices, ready.data.indices, ready.data.terrain);
            if (!pool.has_value())
            {
                continue;   // logged; the mesh never draws
            }

            if (meshes_.size() <= ready.handle.index)
            {
                meshes_.resize(ready.handle.index + 1);
            }
            meshes_[ready.handle.index] =
                MeshSlot{.generation = ready.handle.generation, .pool = *pool, .taken = true};
        }

        for (AssetManager::ReadyTexture& ready : assets.take_ready_textures())
        {
            decoded_.push_back(std::move(ready));
        }
    }

    GeometryPool::Range const* Renderer::mesh_range(MeshHandle handle) const
    {
        if (!handle || handle.index >= meshes_.size())
        {
            return nullptr;
        }
        MeshSlot const& slot = meshes_[handle.index];
        return slot.taken && slot.generation == handle.generation ? &geometry_.range(slot.pool)
                                                                  : nullptr;
    }

    optional<u32vec4> Renderer::material_textures(MaterialAsset const& material,
                                                  AssetManager const& assets) const
    {
        // Albedo and ORM are always sampled once an object is textured, so
        // one left out is white; normal and emission are skipped.
        bool pending = false;
        auto sampled = [&](TextureHandle handle, u32 missing) -> u32 {
            TextureAsset const* const asset = assets.texture(handle);
            if (asset == nullptr || asset->state == AssetState::Failed)
            {
                return missing;
            }
            if (handle.index < textures_.size() && textures_[handle.index] != nullptr &&
                textures_[handle.index]->generation == handle.generation)
            {
                // Uploaded, or failed to upload.
                u32 const slot = textures_[handle.index]->sampled;
                return slot != BindlessSet::kInvalid ? slot : missing;
            }
            pending = true;
            return missing;
        };

        u32vec4 const handles{
            sampled(material.albedo, white_srgb_handle_),
            sampled(material.normal, gpu::kNoTexture),
            sampled(material.orm, white_unorm_handle_),
            sampled(material.emission, gpu::kNoTexture),
        };
        return pending ? nullopt : optional<u32vec4>{handles};
    }

    void Renderer::stream_textures(AssetManager const& assets)
    {
        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;

        // In completion order, as many as fit. A texture that does not fit
        // waits, and so does everything behind it, so textures land in the
        // order they were decoded. A material samples nothing until all its
        // textures have landed, so none draws half-uploaded; the earlier
        // textures' copies were recorded in earlier frames, which the queue
        // has ordered ahead of this one.
        size_t done = 0;
        for (; done < decoded_.size(); ++done)
        {
            AssetManager::ReadyTexture const& entry = decoded_[done];
            TextureAsset const* const         asset = assets.texture(entry.handle);
            if (asset == nullptr)
            {
                continue;   // the handle went stale while it waited
            }
            char const* const name   = asset->name.c_str();
            Pixels const&     pixels = entry.pixels;

            VkDeviceSize const bytes = Texture::upload_bytes(pixels.width, pixels.height);

            // 16 bytes of slack covers the allocation's alignment.
            bool const too_big = bytes + 16 > staging_.bytes_per_slot();
            if (too_big)
            {
                log::error("texture %s: %ux%u needs %llu bytes of staging, over the %llu a "
                           "frame allows", name, pixels.width, pixels.height,
                           static_cast<unsigned long long>(bytes),
                           static_cast<unsigned long long>(staging_.bytes_per_slot()));
            }

            optional<StagingArena::Allocation> staged;
            if (!too_big)
            {
                staged = staging_.allocate(bytes);
                if (!staged.has_value())
                {
                    break;   // out of this frame's budget
                }
            }

            u32 const index = entry.handle.index;
            if (textures_.size() <= index)
            {
                textures_.resize(index + 1);
            }
            textures_[index]             = std::make_unique<GpuTexture>();
            GpuTexture& texture          = *textures_[index];
            texture.generation           = entry.handle.generation;

            VkFormat const format = asset->encoding == TextureEncoding::Srgb
                                        ? VK_FORMAT_R8G8B8A8_SRGB
                                        : VK_FORMAT_R8G8B8A8_UNORM;
            if (too_big || !texture.texture.create(*allocator_, *device_, {format, "material map"},
                                                   pixels.width, pixels.height))
            {
                // Kept, unsampled, so materials stop waiting and leave it out.
                log::error("texture %s is left out", name);
                continue;
            }

            std::memcpy(staged->data, pixels.rgba.data(), bytes);
            pending_uploads_.push_back(PendingUpload{
                .texture = &texture.texture, .buffer = staged->buffer, .offset = staged->offset});

            // Registered now, sampled from this very frame: the copy is
            // recorded ahead of every pass, and the slot is fresh, so no
            // pending command buffer can be reading it.
            texture.sampled = bindless_.add_sampled_image(texture.texture.view(), read_only);
            log::info("texture %s streamed in", name);
        }

        decoded_.erase(decoded_.begin(), decoded_.begin() + static_cast<std::ptrdiff_t>(done));
    }

    void Renderer::record_uploads(VkCommandBuffer command)
    {
        geometry_.record(command);

        for (PendingUpload const& upload : pending_uploads_)
        {
            upload.texture->record_upload(command, upload.buffer, upload.offset);
        }
        pending_uploads_.clear();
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

    bool Renderer::create_view(View& view, VkExtent2D extent)
    {
        VkImageUsageFlags const attachment_sampled =
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VkImageUsageFlags const storage_sampled = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

        view.extent = extent;
        for (Image& history : view.history)
        {
            if (!history.init(*allocator_, *device_, {kHdrFormat, storage_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "TAA history"},
                              extent))
            {
                return false;
            }
        }

        bool const images =
            view.albedo.init(*allocator_, *device_,
                             {kAlbedoFormat, attachment_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "gbuffer albedo"}, extent) &&
            view.normal.init(*allocator_, *device_,
                             {kNormalFormat, attachment_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "gbuffer normal"}, extent) &&
            view.material.init(*allocator_, *device_,
                               {kMaterialFormat, attachment_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "gbuffer material"},
                               extent) &&
            view.motion.init(*allocator_, *device_,
                             {kMotionFormat, attachment_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "gbuffer motion"}, extent) &&
            view.depth.init(*allocator_, *device_,
                            {kDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                             VK_IMAGE_ASPECT_DEPTH_BIT, "depth"},
                            extent) &&
            view.hdr.init(*allocator_, *device_,
                          {kHdrFormat, attachment_sampled | VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_ASPECT_COLOR_BIT, "hdr"},
                          extent) &&
            view.exposure_image.init(*allocator_, *device_,
                                     {VK_FORMAT_R32_SFLOAT, storage_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "exposure"},
                                     VkExtent2D{1, 1});
        if (!images)
        {
            return false;
        }

        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
        view.albedo_handle      = bindless_.add_sampled_image(view.albedo.view(), read_only);
        view.normal_handle      = bindless_.add_sampled_image(view.normal.view(), read_only);
        view.material_handle    = bindless_.add_sampled_image(view.material.view(), read_only);
        view.motion_handle      = bindless_.add_sampled_image(view.motion.view(), read_only);
        view.depth_handle       = bindless_.add_sampled_image(view.depth.view(), read_only);
        view.hdr_sampled_handle = bindless_.add_sampled_image(view.hdr.view(), read_only);
        view.hdr_storage_handle = bindless_.add_storage_image(view.hdr.view());
        for (size_t index = 0; index < view.history.size(); ++index)
        {
            view.history_sampled_handles[index] = bindless_.add_sampled_image(view.history[index].view(), read_only);
            view.history_storage_handles[index] = bindless_.add_storage_image(view.history[index].view());
        }
        view.exposure_storage_handle = bindless_.add_storage_image(view.exposure_image.view());
        view.exposure_sampled_handle = bindless_.add_sampled_image(view.exposure_image.view(), read_only);

        VkBufferUsageFlags const storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        for (ViewBuffers& buffers : view.buffers)
        {
            if (!buffers.frame.init_mapped(*allocator_, sizeof(gpu::Frame), storage) ||
                !buffers.objects.init_mapped(*allocator_, kMaxObjects * sizeof(gpu::Object), storage) ||
                !buffers.lights.init_mapped(*allocator_, kMaxLights * sizeof(gpu::Light), storage) ||
                !buffers.shadow_views.init_mapped(*allocator_, kShadowViewCount * sizeof(gpu::ShadowView), storage) ||
                !buffers.atmosphere.init_mapped(*allocator_, sizeof(gpu::Atmosphere), storage) ||
                !buffers.draws.init_mapped(*allocator_, kMaxObjects * sizeof(VkDrawIndexedIndirectCommand),
                                           VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT))
            {
                return false;
            }
            buffers.frame_handle   = bindless_.add_storage_buffer(buffers.frame.handle(), buffers.frame.size());
            buffers.objects_handle = bindless_.add_storage_buffer(buffers.objects.handle(), buffers.objects.size());
            buffers.lights_handle  = bindless_.add_storage_buffer(buffers.lights.handle(), buffers.lights.size());
            buffers.shadow_views_handle =
                bindless_.add_storage_buffer(buffers.shadow_views.handle(), buffers.shadow_views.size());
            buffers.atmosphere_handle =
                bindless_.add_storage_buffer(buffers.atmosphere.handle(), buffers.atmosphere.size());
        }
        return true;
    }

    bool Renderer::resize_view(View& view, VkExtent2D extent)
    {
        view.extent = extent;
        if (!view.albedo.resize(extent) || !view.normal.resize(extent) || !view.material.resize(extent) ||
            !view.motion.resize(extent) || !view.depth.resize(extent) || !view.hdr.resize(extent) ||
            !view.history[0].resize(extent) || !view.history[1].resize(extent))
        {
            return false;
        }

        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
        bindless_.update_sampled_image(view.albedo_handle, view.albedo.view(), read_only);
        bindless_.update_sampled_image(view.normal_handle, view.normal.view(), read_only);
        bindless_.update_sampled_image(view.material_handle, view.material.view(), read_only);
        bindless_.update_sampled_image(view.motion_handle, view.motion.view(), read_only);
        bindless_.update_sampled_image(view.depth_handle, view.depth.view(), read_only);
        bindless_.update_sampled_image(view.hdr_sampled_handle, view.hdr.view(), read_only);
        bindless_.update_storage_image(view.hdr_storage_handle, view.hdr.view());
        for (size_t index = 0; index < view.history.size(); ++index)
        {
            bindless_.update_sampled_image(view.history_sampled_handles[index], view.history[index].view(), read_only);
            bindless_.update_storage_image(view.history_storage_handles[index], view.history[index].view());
        }
        view.history_valid = false;
        return true;
    }

    void Renderer::shutdown_view(View& view)
    {
        view.albedo.shutdown();
        view.normal.shutdown();
        view.material.shutdown();
        view.motion.shutdown();
        view.depth.shutdown();
        view.hdr.shutdown();
        for (Image& history : view.history)
        {
            history.shutdown();
        }
        view.exposure_image.shutdown();
        for (ViewBuffers& buffers : view.buffers)
        {
            buffers.frame.shutdown();
            buffers.objects.shutdown();
            buffers.lights.shutdown();
            buffers.shadow_views.shutdown();
            buffers.atmosphere.shutdown();
            buffers.draws.shutdown();
        }
    }

    bool Renderer::create_sensor(VkFormat display_format)
    {
        sensor_.name = "sensor";
        VkExtent2D const extent{config::kSensorWidth, config::kSensorHeight};
        if (!create_view(sensor_, extent) ||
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
                                    {kInstrumentFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                     VK_IMAGE_ASPECT_COLOR_BIT, "instruments"},
                                    VkExtent2D{instruments::kAtlasWidth, instruments::kAtlasHeight}))
        {
            return false;
        }
        instrument_handle_ = bindless_.add_sampled_image(instrument_image_.view(), VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL);
        return true;
    }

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

    bool Renderer::on_swapchain_changed(VulkanSwapchain const& swapchain)
    {
        VkExtent2D const extent = swapchain.extent();

        if (!resize_view(main_, extent))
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

    void Renderer::upload(Scene const& scene, AssetManager const& assets, VkExtent2D extent,
                          FrameResources& resources)
    {
        f64 const aspect = static_cast<f64>(extent.width) / static_cast<f64>(extent.height);

        // Everything below reads the list, not the scene's registry.
        extract(scene, assets, render_list_);
        CameraView const& camera = render_list_.camera;
        f64mat4 const     view   = camera.view();

        // Shadows are planned from the main camera, which every view shares.
        Starlight const star = render_list_.star.value_or(Starlight{});
        plan_shadows(camera, star.direction, render_list_.lights, aspect, shadow_plan_);

        // The atmosphere the camera sees. The LUTs hold the air alone, not
        // where it is.
        atmosphere_drawn_ = render_list_.atmosphere.has_value();
        if (atmosphere_drawn_)
        {
            AtmosphereView const& air  = *render_list_.atmosphere;
            bool const            same = lut_atmosphere_.has_value() && lut_atmosphere_->radius == air.radius &&
                              lut_atmosphere_->ground_albedo == air.ground_albedo &&
                              lut_atmosphere_->atmosphere == air.atmosphere;
            if (!same)
            {
                lut_atmosphere_ = air;
                rebuild_luts_   = true;
            }
        }

        // The terrain palette, each material resolved as an object's is: its
        // maps once every one has landed, its flat colour until then.
        if (terrain_palette_.has_value())
        {
            auto* const palette = static_cast<gpu::TerrainMaterial*>(resources.terrain.mapped());
            for (size_t index = 0; index < gpu::kTerrainMaterialCount; ++index)
            {
                u32vec4 textures{gpu::kNoTexture};
                f32     inverse_tile = 1.0f;
                if (MaterialAsset const* material = assets.material(terrain_palette_->materials[index]))
                {
                    if (optional<u32vec4> const live = material_textures(*material, assets))
                    {
                        textures = *live;
                    }
                    inverse_tile = 1.0f / material->tile.x;
                }
                gpu::TerrainMaterial const entry{
                    .textures = textures,
                    .params   = f32vec4{inverse_tile, terrain_palette_->albedo[index]},
                    .surface  = f32vec4{terrain_palette_->roughness[index], 0.0f, 0.0f, 0.0f},
                };
                std::memcpy(&palette[index], &entry, sizeof(entry));
            }
        }

        // Debug lines, in the main view: each end through the view in f64
        // before it narrows.
        debug_vertices_ = 0;
        if (debug_lines_ != nullptr && !debug_lines_->empty())
        {
            span<DebugLines::Line const> lines = debug_lines_->lines();
            if (lines.size() > config::kMaxDebugLines)
            {
                if (!debug_overflowed_)
                {
                    log::warn("renderer: %zu debug lines, past the %u a frame holds; the rest are left out",
                              lines.size(), config::kMaxDebugLines);
                    debug_overflowed_ = true;
                }
                lines = lines.first(config::kMaxDebugLines);
            }

            auto* const out = static_cast<gpu::DebugVertex*>(resources.debug_lines.mapped());
            auto const  end = [&](f64vec3 const& p, u32 colour) {
                return gpu::DebugVertex{.position = f32vec3{f64vec3{view * f64vec4{p, 1.0}}}, .colour = colour};
            };
            for (size_t index = 0; index < lines.size(); ++index)
            {
                gpu::DebugVertex const ends[2]{end(lines[index].a, lines[index].colour),
                                               end(lines[index].b, lines[index].colour)};
                std::memcpy(&out[2 * index], ends, sizeof(ends));
            }
            debug_vertices_ = static_cast<u32>(2 * lines.size());
        }

        // Each map's casters: one indirect draw per caster, its
        // firstInstance the matrix slot, world -> map clip composed with
        // each model matrix in f64. No view is involved.
        u32 const   object_count      = static_cast<u32>(render_list_.objects.size());
        u32 const   shadow_view_count = shadow_plan_.cascade_count + shadow_plan_.spot_count;
        auto* const shadow_matrices   = static_cast<f32mat4*>(resources.shadow_matrices.mapped());
        auto* const shadow_draws      = static_cast<VkDrawIndexedIndirectCommand*>(resources.shadow_draws.mapped());
        for (u32 index = 0; index < shadow_view_count; ++index)
        {
            ShadowMapView const& map           = shadow_plan_.views[index];
            f64mat4 const        world_to_clip = map.projection * map.light_view;

            u32& casters = shadow_draws_[index];
            casters      = 0;
            for (u32 object = 0; object < object_count; ++object)
            {
                // An impostor's mesh is only the cover its sphere is traced
                // under, and the body's shadow is the lighting pass's.
                RenderObject const&        caster = render_list_.objects[object];
                GeometryPool::Range const* range  = mesh_range(caster.renderable.mesh);
                bool const impostor = caster.body_map.has_value() && caster.body_map->impostor;
                if (range == nullptr || !range->resident || impostor ||
                    !map.may_cast(caster.bounds_centre, caster.bounds_radius))
                {
                    continue;
                }

                u32 const slot = index * kMaxObjects + object;
                f32mat4 const matrix{world_to_clip * caster.model};
                std::memcpy(&shadow_matrices[slot], &matrix, sizeof(matrix));

                shadow_draws[index * kMaxObjects + casters++] = draw_command(*range, slot);
            }
        }
        for (u32 index = shadow_view_count; index < kShadowViewCount; ++index)
        {
            shadow_draws_[index] = 0;
        }

        // The sensor, once for every view screen, when any of them is drawn,
        // in view and near: before the main view, whose frame then says how
        // to show it. Fitted to every screen, seen or not, so the picture
        // does not change as screens come into view. A sensor that skipped
        // frames starts again with nothing to reproject.
        sensor_drawn_ = false;
        optional<ScreenUpload> screen;
        if (render_list_.sensor.has_value())
        {
            f64mat4 const projection = camera.projection(aspect);
            sensor_screens_.clear();
            bool wanted = false;
            for (RenderObject const& object : render_list_.objects)
            {
                if (!object.screen.has_value())
                {
                    continue;
                }
                sensor_screens_.push_back(*object.screen);

                GeometryPool::Range const* range = mesh_range(object.renderable.mesh);
                f64vec3 const              centre{view * f64vec4{object.bounds_centre, 1.0}};
                bool const near = glm::length(object.bounds_centre - camera.position) - object.bounds_radius <=
                                  config::kSensorRange;
                wanted = wanted || (range != nullptr && range->resident && near &&
                                    sphere_in_view(centre, object.bounds_radius, projection[0][0], projection[1][1]));
            }

            if (wanted)
            {
                SensorFeed const& feed = *render_list_.sensor;
                f64 const sensor_aspect =
                    static_cast<f64>(sensor_.extent.width) / static_cast<f64>(sensor_.extent.height);
                CameraView const sensor = sensor_camera(feed, sensor_screens_, sensor_aspect);
                if (!sensor_was_drawn_)
                {
                    sensor_.history_valid = false;
                    sensor_.previous_view.reset();
                    sensor_.previous_models.clear();
                }
                upload_view(sensor_, sensor, scene, assets, nullptr);

                // The symbols are a flown ship's; slower than the least speed
                // it heads nowhere worth marking.
                f32vec4 heading{0.0f};
                if (feed.velocity.has_value())
                {
                    f64 const speed = glm::length(*feed.velocity);
                    heading = speed > config::kHeadingMinSpeed
                                  ? f32vec4{f32vec3{glm::conjugate(feed.rotation) * (*feed.velocity / speed)}, 2.0f}
                                  : f32vec4{0.0f, 0.0f, 1.0f, 1.0f};
                }

                screen = ScreenUpload{
                    .projection = sensor.projection(sensor_aspect) * f64mat4{f64mat3{sensor.view()}} *
                                  f64mat4{glm::mat3_cast(feed.rotation)},
                    .velocity   = heading,
                };
                sensor_drawn_ = true;
            }
        }
        sensor_was_drawn_ = sensor_drawn_;

        upload_view(main_, camera, scene, assets, screen.has_value() ? &*screen : nullptr);
    }

    void Renderer::upload_view(View& target, CameraView const& camera, Scene const& scene, AssetManager const& assets,
                               ScreenUpload const* screen)
    {
        bool const         main      = &target == &main_;
        bool const         displays  = main && instruments_ != nullptr;
        VkExtent2D const   extent    = target.extent;
        ViewBuffers&       buffers   = target.buffers[frame_];
        FrameResources&    resources = frames_[frame_];
        f64 const aspect = static_cast<f64>(extent.width) / static_cast<f64>(extent.height);

        // The first frame has no last one, so nothing has moved.
        f64mat4 const view                = camera.view();
        f64mat4 const projection          = camera.projection(aspect);
        f64mat4 const previous_view       = target.previous_view.value_or(view);
        f64mat4 const previous_projection = target.previous_view.has_value() ? target.previous_projection
                                                                             : projection;
        target.previous_view       = view;
        target.previous_projection = projection;

        // TAA's jitter: a Halton (2, 3) point within the pixel, restarting
        // with the history, as an NDC offset. Only this frame's rasterising
        // projection carries it, in the third column: last frame's, kept for
        // motion vectors, never does.
        f64vec2 jitter{0.0};
        u32vec2 history{0u};
        if (taa_)
        {
            if (!target.history_valid)
            {
                target.jitter_index = 0;
            }
            u32 const point = target.jitter_index % config::kTaaJitterCount + 1;
            jitter          = (f64vec2{halton(point, 2), halton(point, 3)} - 0.5) * 2.0 /
                     f64vec2{static_cast<f64>(extent.width), static_cast<f64>(extent.height)};
            ++target.jitter_index;

            target.history_write ^= 1u;
            history = u32vec2{target.history_sampled_handles[target.history_write ^ 1u],
                              target.history_storage_handles[target.history_write]};
        }
        f64mat4 jittered = projection;
        jittered[2][0]   = -jitter.x;
        jittered[2][1]   = -jitter.y;

        // The sky's reprojection: a direction through this frame's rotation
        // back to the world, through last frame's to its clip space.
        f64mat4 const sky_reprojection =
            previous_projection * f64mat4{f64mat3{previous_view}} * f64mat4{glm::transpose(f64mat3{view})};

        // Log-depth slice mapping: slice = log(d) * scale + bias, which puts
        // kClusterNear at 0 and kClusterFar at kClustersZ.
        f32 const log_ratio = std::log(kClusterFar / kClusterNear);
        f32 const scale     = static_cast<f32>(kClustersZ) / log_ratio;
        f32 const bias      = -static_cast<f32>(kClustersZ) * std::log(kClusterNear) / log_ratio;

        // Direction and strength of the star from where the camera is: the
        // whole scene is small against an astronomical unit, so one direction
        // and one illuminance serve every pixel. No star, no starlight.
        Starlight const star        = render_list_.star.value_or(Starlight{});
        f64vec3 const   sun_world   = star.direction;
        f64vec3 const   sun_view    = f64vec3{view * f64vec4{sun_world, 0.0}};
        f32 const       illuminance = static_cast<f32>(star.illuminance);

        // The environment's ground is a Lambertian plane lit by the star:
        // radiance albedo * E * cos(elevation) / pi, zero once the star sets.
        // No body, no environment: black, with the camera's up standing in.
        constexpr f64 kPi = 3.14159265358979323846;

        Surroundings const surroundings = render_list_.surroundings.value_or(Surroundings{
            .up = camera.orientation * f64vec3{0.0, 1.0, 0.0}, .ground_albedo = {}, .sky_fill = 0.0f,
            .altitude = 0.0});
        f64vec3 const up_world  = surroundings.up;
        f64vec3 const up_view   = glm::normalize(f64vec3{view * f64vec4{up_world, 0.0}});
        f64 const     sun_up    = std::max(glm::dot(up_world, sun_world), 0.0);
        f32vec3 const ground    = surroundings.ground_albedo * star.colour *
                                  static_cast<f32>(static_cast<f64>(illuminance) * sun_up / kPi);
        f32vec3 const sky       = ground * surroundings.sky_fill;

        // The extract has already capped both at the buffers' sizes.
        u32 const light_count  = static_cast<u32>(render_list_.lights.size());
        u32 const object_count = static_cast<u32>(render_list_.objects.size());

        f32 const shadow_far = config::kShadowDistance;

        // The atmosphere the camera sees, in kilometres, its centre through
        // the view in f64 and the camera's altitude over it differenced in
        // f64, where f32 would lose metres.
        u32vec4 atmosphere_handles{gpu::kNoAtmosphere, transmittance_sampled_handle_,
                                   multiscatter_sampled_handle_, lut_sampler_handle_};
        target.sky_view_drawn = false;
        if (atmosphere_drawn_)
        {
            AtmosphereView const& air  = *render_list_.atmosphere;
            Atmosphere const&     gas  = air.atmosphere;
            constexpr f64         kKm  = 1e-3;
            constexpr f32         kPer = 1e3f;   // per metre -> per kilometre

            f64vec3 const centre   = f64vec3{view * f64vec4{air.centre, 1.0}} * kKm;
            f64 const     altitude = (glm::length(camera.position - air.centre) - air.radius) * kKm;
            f64 const     sun_cos  = std::cos(config::kSunAngularRadius);

            gpu::Atmosphere const gpu_air{
                .planet         = f32vec4{f32vec3{centre}, static_cast<f32>(air.radius * kKm)},
                .shell          = f32vec4{static_cast<f32>((air.radius + gas.height) * kKm),
                                          static_cast<f32>(altitude), static_cast<f32>(sun_cos),
                                          static_cast<f32>(2.0 * kPi * (1.0 - sun_cos))},
                .rayleigh       = f32vec4{gas.rayleigh_scattering * kPer, gas.rayleigh_scale_height / kPer},
                .mie            = f32vec4{gas.mie_scattering * kPer, gas.mie_scale_height / kPer},
                .mie_absorption = f32vec4{gas.mie_absorption * kPer, gas.mie_g},
                .ozone          = f32vec4{gas.ozone_absorption * kPer, gas.ozone_peak / kPer},
                .ground         = f32vec4{air.ground_albedo, 0.5f * gas.ozone_width / kPer},
                .surroundings   = f32vec4{surroundings.ground_albedo, surroundings.sky_fill},
                .handles        = u32vec4{transmittance_storage_handle_, multiscatter_storage_handle_,
                                          atmosphere_ambient_handle_, sky_view_storage_handle_},
                .sky_view       = u32vec4{sky_view_sampled_handle_, altitude < gas.height * kKm ? 1u : 0u, 0u, 0u},
            };
            target.sky_view_drawn = gpu_air.sky_view.y != 0u;
            std::memcpy(buffers.atmosphere.mapped(), &gpu_air, sizeof(gpu_air));
            atmosphere_handles.x = buffers.atmosphere_handle;
        }

        u32 const terrain_handle = terrain_palette_.has_value() ? resources.terrain_handle : BindlessSet::kInvalid;
        u32 const debug_handle   = main && debug_vertices_ > 0 ? resources.debug_lines_handle : BindlessSet::kInvalid;

        gpu::Frame const frame{
            .projection    = f32mat4{jittered},
            .screen        = f32vec4{static_cast<f32>(extent.width), static_cast<f32>(extent.height),
                                     1.0f / static_cast<f32>(extent.width),
                                     1.0f / static_cast<f32>(extent.height)},
            .cluster_depth = f32vec4{kClusterNear, kClusterFar, scale, bias},
            .cluster_grid  = u32vec4{kClustersX, kClustersY, kClustersZ, kMaxLightsPerCluster},
            .sun_direction = f32vec4{f32vec3{glm::normalize(sun_view)}, 0.0f},
            .sun_radiance  = f32vec4{star.colour * illuminance, 0.0f},
            .env_up        = f32vec4{f32vec3{up_view}, 0.0f},
            .env_sky       = f32vec4{sky, 0.0f},
            .env_ground    = f32vec4{ground, 0.0f},
            .counts        = u32vec4{light_count, shadow_plan_.cascade_count, kMaxObjects, 0u},
            // The cascades were fitted to the main view; any other picks by
            // which map holds each pixel.
            .shadow        = f32vec4{shadow_far, shadow_far * (1.0f - config::kShadowFadeFraction),
                                     config::kShadowNormalOffset, main ? 0.0f : 1.0f},
            .exposure_range  = f32vec4{config::kExposureLogMin, config::kExposureLogRange,
                                       config::kExposureLowPercentile,
                                       config::kExposureHighPercentile},
            .exposure_adapt  = f32vec4{static_cast<f32>(frame_seconds_),
                                       config::kExposureSpeedBrighter, config::kExposureSpeedDarker,
                                       config::kExposureCompensation},
            // Nothing stored yet on the first frame, so it jumps too.
            .exposure_limits = f32vec4{config::kExposureMinEv, config::kExposureMaxEv,
                                       exposure_jump_ || !target.exposure_written ? 1.0f : 0.0f,
                                       scene.ev100},
            .atmosphere      = atmosphere_handles,
            // Pre-exposed by what tonemap will apply: last frame's metering,
            // or the pinned or scene EV before there is any.
            .taa              = f32vec4{static_cast<f32>(jitter.x), static_cast<f32>(jitter.y),
                                        target.history_valid ? 0.0f : 1.0f,
                                        exposure_from_ev100(fixed_ev100_.value_or(scene.ev100))},
            .taa_images       = u32vec4{history.x, history.y,
                                        config::kAutoExposure && target.exposure_written && !fixed_ev100_.has_value()
                                            ? target.exposure_sampled_handle
                                            : BindlessSet::kInvalid,
                                        lut_sampler_handle_},
            .sky_reprojection = f32mat4{sky_reprojection},
            .post             = f32vec4{taa_ ? config::kCasSharpness : 0.0f, 0.0f, 0.0f, 0.0f},
            .terrain          = u32vec4{terrain_handle, config::kSurfaceMapFace, config::kSurfaceMapBorder, 0u},
            .debug            = u32vec4{debug_handle, 0u, 0u, 0u},
            .screen_projection = f32mat4{screen != nullptr ? screen->projection : f64mat4{1.0}},
            .screen_images = u32vec4{screen != nullptr ? sensor_display_handle_ : BindlessSet::kInvalid,
                                     lut_sampler_handle_, displays ? instrument_handle_ : BindlessSet::kInvalid, 0u},
            .screen_velocity = screen != nullptr ? screen->velocity : f32vec4{0.0f},
            .cabin           = f32vec4{config::kCabinAmbient[0], config::kCabinAmbient[1], config::kCabinAmbient[2],
                                       0.0f},
            .instruments     = f32vec4{config::kInstrumentLuminance, static_cast<f32>(instruments::kAtlasWidth),
                                       static_cast<f32>(instruments::kAtlasHeight), 0.0f},
            .dome_region     = instruments::uv_region(instruments::kDome),
        };
        std::memcpy(buffers.frame.mapped(), &frame, sizeof(frame));

        // Each map's lookup goes view -> world -> light clip. The inverse view
        // carries the camera's large world position, which the light's view
        // cancels; composed in f64, only the small result is narrowed.
        f64mat4 const view_to_world = glm::inverse(view);

        u32 const   shadow_view_count = shadow_plan_.cascade_count + shadow_plan_.spot_count;
        auto* const shadow_views      = static_cast<gpu::ShadowView*>(buffers.shadow_views.mapped());
        auto* const draws             = static_cast<VkDrawIndexedIndirectCommand*>(buffers.draws.mapped());
        target.gbuffer_draws          = 0;

        for (u32 index = 0; index < shadow_view_count; ++index)
        {
            ShadowMapView const& map           = shadow_plan_.views[index];
            f64mat4 const        world_to_clip = map.projection * map.light_view;

            gpu::ShadowView const gpu_view{
                .view_to_clip = f32mat4{world_to_clip * view_to_world},
                .params       = f32vec4{static_cast<f32>(map.far_distance),
                                        static_cast<f32>(map.texel), map.strength,
                                        map.perspective ? 1.0f : 0.0f},
                .image        = u32vec4{shadow_map_handles_[index], 0u, 0u, 0u},
            };
            std::memcpy(&shadow_views[index], &gpu_view, sizeof(gpu_view));
        }

        // Composing view * model in f64 cancels the large world translations
        // against each other; only then is the result narrowed.
        auto* const objects = static_cast<gpu::Object*>(buffers.objects.mapped());
        for (u32 index = 0; index < object_count; ++index)
        {
            RenderObject const& object     = render_list_.objects[index];
            Renderable const&   renderable = object.renderable;

            // Last frame's, and this frame's kept for the next.
            f64mat4 const previous_model = target.previous_models.contains(object.entity)
                                               ? target.previous_models.get(object.entity)
                                               : object.model;
            target.current_models.emplace(object.entity, object.model);

            f64mat4 const model_view          = view * object.model;
            f64mat4 const previous_model_view = previous_view * previous_model;
            f64mat3 const normal_matrix = glm::transpose(glm::inverse(f64mat3{model_view}));

            // Untextured, with flat factors, until every map has landed; no
            // material at all draws the same way for good.
            u32vec4 textures{gpu::kNoTexture};
            f32vec4 texture_scale{0.0f};
            bool    hide_emission = false;
            if (MaterialAsset const* material = assets.material(renderable.material))
            {
                // An emissive factor meant to be masked by a map would light
                // the whole surface until the map is drawn.
                optional<u32vec4> const live = material_textures(*material, assets);
                if (live.has_value())
                {
                    textures = *live;
                }
                hide_emission = static_cast<bool>(material->emission) && !live.has_value();

                // (1, 1, 1, 1) makes the shader's stretch exactly 1, which
                // leaves an atlas's UVs alone whatever the object's scale.
                texture_scale = material->tiling
                                    ? f32vec4{object.scale / material->tile.x,
                                              material->tile.x / material->tile.y}
                                    : f32vec4{1.0f};
            }

            // Terrain chunks, the objects with a Geomorph, carry a
            // TerrainVertex each: flag 1 morphs toward its target, flag 2
            // blends the terrain palette by its materials, whose UVs are then
            // metres, left for each material's own tile.
            f32vec4 morph{0.0f};
            u32vec4 morph_masks{0u};
            f32vec4 period_offset{0.0f};
            if (object.geomorph.has_value())
            {
                Geomorph const& geomorph = *object.geomorph;
                u32 const       flags    = (geomorph_ ? 1u : 0u) | (terrain_palette_.has_value() ? 2u : 0u);
                morph       = f32vec4{geomorph.start, 1.0f / std::max(geomorph.end - geomorph.start, 1e-3f),
                                      geomorph.extent, geomorph.voxel};
                morph_masks = u32vec4{geomorph.coarser, geomorph.finer, flags, terrain_vertices_handle_};
                period_offset = f32vec4{geomorph.period_offset, static_cast<f32>(geomorph.face)};
                if (terrain_palette_.has_value())
                {
                    texture_scale = f32vec4{1.0f};
                }
            }

            // Shaded from its body's surface map once the map's textures have
            // landed: a coarse chunk with flag 4, which leaves its palette
            // alone until then, and an impostor, which draws nothing until
            // then.
            f32vec4 surface_map{0.0f};
            bool    impostor = false;
            if (object.body_map.has_value())
            {
                BodyMap const&             body_map = *object.body_map;
                MaterialAsset const* const map      = assets.material(body_map.material);
                optional<u32vec4> const    live     = map != nullptr ? material_textures(*map, assets) : nullopt;
                impostor                            = body_map.impostor;
                if (live.has_value())
                {
                    textures    = *live;
                    surface_map = impostor ? f32vec4{body_map.height, 0.0f, body_map.radius}
                                           : f32vec4{body_map.corner, body_map.radius};
                    if (!impostor)
                    {
                        morph_masks.z |= 4u;
                    }
                }
                else if (impostor)
                {
                    continue;
                }
            }

            // Every view screen shows the sensor when it was drawn, with flag
            // 8 and its own angles. Its UVs are angles, so they stay as they
            // are.
            f32vec4 view_screen{0.0f};
            if (screen != nullptr && object.screen.has_value())
            {
                ViewScreen const& angles = *object.screen;
                morph_masks.z |= 8u;
                texture_scale = f32vec4{1.0f};
                view_screen   = f32vec4{static_cast<f32>(angles.azimuth), static_cast<f32>(angles.elevation_high),
                                        static_cast<f32>(angles.elevation_high - angles.elevation_low),
                                        config::kViewScreenLuminance};
            }
            if (displays && object.display.has_value())
            {
                morph_masks.z |= 32u;
                texture_scale = f32vec4{1.0f};
                view_screen   = instruments::uv_region(instruments::kMfds[object.display->slot].region);
            }
            if (object.indoors)
            {
                morph_masks.z |= 16u;
            }

            gpu::Object const gpu_object{
                .mvp               = f32mat4{jittered * model_view},
                .prev_mvp          = f32mat4{previous_projection * previous_model_view},
                .model_view        = f32mat4{model_view},
                .normal_view       = f32mat4{f64mat4{normal_matrix}},
                .albedo_roughness  = f32vec4{renderable.albedo, renderable.roughness},
                .emissive_metallic = f32vec4{hide_emission ? f32vec3{0.0f} : renderable.emissive,
                                             renderable.metallic},
                .textures          = textures,
                .texture_scale     = texture_scale,
                .morph             = morph,
                .morph_masks       = morph_masks,
                .period_offset     = period_offset,
                .surface_map       = surface_map,
                .screen            = view_screen,
            };
            std::memcpy(&objects[index], &gpu_object, sizeof(gpu_object));

            // A mesh still waiting for its upload is left out, not drawn
            // from memory that holds nothing yet; so is one out of view.
            GeometryPool::Range const* range = mesh_range(renderable.mesh);
            // A morph target lies in the parent's cell, which can reach a
            // parent voxel past the chunk's own box.
            f64vec3 const centre{view * f64vec4{object.bounds_centre, 1.0}};
            f64 const     radius = object.bounds_radius +
                               (object.geomorph.has_value() ? 2.0 * static_cast<f64>(object.geomorph->voxel) : 0.0);
            if (range != nullptr && range->resident &&
                sphere_in_view(centre, radius, projection[0][0], projection[1][1]))
            {
                if (impostor)
                {
                    impostor_order_.push_back(draw_command(*range, index));
                    continue;
                }
                f64 const nearest = std::max(glm::length(centre) - radius, 0.0);
                gbuffer_order_.emplace_back(nearest, draw_command(*range, index));
            }
        }

        // Ties, every chunk the camera stands in, keep object order.
        std::ranges::stable_sort(gbuffer_order_, {}, [](auto const& entry) { return entry.first; });
        for (auto const& [distance, command] : gbuffer_order_)
        {
            draws[target.gbuffer_draws++] = command;
        }
        gbuffer_order_.clear();

        // Every object is one draw at most, so these still fit.
        target.impostor_draws = static_cast<u32>(impostor_order_.size());
        std::ranges::copy(impostor_order_, draws + target.gbuffer_draws);
        impostor_order_.clear();

        // Only this frame's objects carry over, so a destroyed entity's entry
        // goes with it, and a recycled entity id never meets a stale one.
        std::swap(target.previous_models, target.current_models);
        target.current_models.clear();

        auto* const lights = static_cast<gpu::Light*>(buffers.lights.mapped());
        for (u32 index = 0; index < light_count; ++index)
        {
            RenderLight const& source = render_list_.lights[index];
            Light const&       light  = source.light;
            f64vec4 const      view_position  = view * f64vec4{source.position, 1.0};
            f64vec3 const      view_direction = f64vec3{view * f64vec4{source.direction, 0.0}};

            u32 shadow = gpu::kNoShadow;
            for (u32 slot = 0; slot < shadow_plan_.spot_count; ++slot)
            {
                if (shadow_plan_.spot_lights[slot] == index)
                {
                    shadow = config::kCascadeCount + slot;
                }
            }

            gpu::Light const gpu_light{
                .position_radius     = f32vec4{f32vec3{view_position}, light.radius},
                .colour_intensity    = f32vec4{light.colour, light.intensity},
                .direction_cos_outer = f32vec4{f32vec3{glm::normalize(view_direction)},
                                               light.cos_outer},
                .cos_inner           = light.cos_inner,
                .shadow              = shadow,
                .pad0                = 0,
                .pad1                = 0,
            };
            std::memcpy(&lights[index], &gpu_light, sizeof(gpu_light));
        }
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

        FrameResources const& resources = frames_[frame_];

        // Each mark() below closes the section since the previous stamp. The
        // G-buffer section also absorbs any wait on the acquire semaphore,
        // which its colour output stage is gated on -- see CLAUDE.md.
        timestamps_.begin(command, frame_);

        // -- 0. uploads ------------------------------------------------------
        // Before every pass, so anything uploaded is readable this frame.
        // Each texture's own barriers end in READ_ONLY_OPTIMAL for the
        // fragment stage, which is where materials are sampled.
        record_uploads(command);
        timestamps_.mark(command, "uploads");

        // -- 0b. the ship's instruments ---------------------------------------
        // Before anything is bound below, since it binds its own buffers and
        // pipeline.
        record_instruments(command);
        timestamps_.mark(command, "instruments");

        // The main view's, for the passes every view shares: shadows read only
        // the shadow matrices, the LUT builds only the air.
        gpu::Push push = view_push(main_, scene);

        u32 const shadow_view_count = shadow_plan_.cascade_count + shadow_plan_.spot_count;

        // The pipeline layouts are identical in their set and push ranges, so
        // binding the set once per bind point serves every pipeline after it.
        VkDescriptorSet const set = bindless_.set();
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                gbuffer_pipeline_.layout(), 0, 1, &set, 0, nullptr);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE,
                                lighting_pipeline_.layout(), 0, 1, &set, 0, nullptr);

        // -- 1. shadow maps' entry -------------------------------------------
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
                entry[index] = {shadow_maps_[index].handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, kCompute, 0,
                                kDepthTests, kDepthWrite, VK_IMAGE_ASPECT_DEPTH_BIT};
            }
            if (shadow_view_count > 0)
            {
                barrier(command, span<Transition const>{entry.data(), shadow_view_count});
            }
        }

        // -- 2. shadow maps --------------------------------------------------
        // Depth only, before the G-buffer. Nothing here waits on the acquire
        // semaphore, which gates colour output only.
        // Every pass draws from the one geometry pool, bound once here: vertex
        // and index buffers are command buffer state, not pipeline state.
        constexpr VkDeviceSize kDrawStride = sizeof(VkDrawIndexedIndirectCommand);
        geometry_.bind(command);

        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_pipeline_.handle());
        vkCmdPushConstants(command, shadow_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0,
                           sizeof(push), &push);
        for (u32 index = 0; index < shadow_view_count; ++index)
        {
            u32 const  size = index < config::kCascadeCount ? config::kCascadeResolution
                                                            : config::kSpotShadowResolution;
            VkExtent2D const map_extent{size, size};

            VkRenderingAttachmentInfo const depth = depth_attachment(shadow_maps_[index].view());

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
            vkCmdSetDepthBias(command, config::kShadowBiasConstant, 0.0f,
                              config::kShadowBiasSlope);

            // Still begun and cleared with no casters: lighting samples every
            // map the plan names.
            if (shadow_draws_[index] > 0)
            {
                vkCmdDrawIndexedIndirect(command, resources.shadow_draws.handle(),
                                         index * kMaxObjects * kDrawStride,
                                         shadow_draws_[index], static_cast<u32>(kDrawStride));
            }

            vkCmdEndRendering(command);
        }

        // Readable by every view's lighting, in compute.
        {
            array<Transition, kShadowViewCount> reads{};
            for (u32 index = 0; index < shadow_view_count; ++index)
            {
                reads[index] = {shadow_maps_[index].handle(), VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT};
            }
            if (shadow_view_count > 0)
            {
                barrier(command, span<Transition const>{reads.data(), shadow_view_count});
            }
        }

        // -- 2b. the atmosphere's LUTs, when the air changed -----------------
        // Sampled by earlier frames' lighting and apply passes, all compute,
        // and read-only between rebuilds. Multiple scattering reads
        // transmittance, so the two are built in turn.
        if (atmosphere_drawn_ && rebuild_luts_)
        {
            constexpr VkPipelineStageFlags2 kCompute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            constexpr VkAccessFlags2        kWrite   = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            constexpr VkAccessFlags2        kSampled = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

            VkImageLayout const from = luts_built_ ? VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
            Transition const to_storage[]{
                {transmittance_lut_.handle(), from, VK_IMAGE_LAYOUT_GENERAL, kCompute, 0, kCompute, kWrite},
                {multiscatter_lut_.handle(), from, VK_IMAGE_LAYOUT_GENERAL, kCompute, 0, kCompute, kWrite},
            };
            barrier(command, to_storage);

            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, transmittance_pipeline_.handle());
            vkCmdPushConstants(command, transmittance_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push),
                               &push);
            vkCmdDispatch(command, groups(config::kTransmittanceLutWidth, 8),
                          groups(config::kTransmittanceLutHeight, 8), 1);

            Transition const transmittance_ready[]{
                {transmittance_lut_.handle(), VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, kCompute,
                 kWrite, kCompute, kSampled},
            };
            barrier(command, transmittance_ready);

            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, multiscatter_pipeline_.handle());
            vkCmdDispatch(command, groups(config::kMultiscatterLutSize, 8), groups(config::kMultiscatterLutSize, 8),
                          1);

            Transition const multiscatter_ready[]{
                {multiscatter_lut_.handle(), VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, kCompute,
                 kWrite, kCompute, kSampled},
            };
            barrier(command, multiscatter_ready);

            rebuild_luts_ = false;
            luts_built_   = true;
        }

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

    gpu::Push Renderer::view_push(View const& view, Scene const& scene) const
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
            .pad0               = 0,
            .exposure           = exposure_from_ev100(scene.ev100),
            .debug_view         = static_cast<u32>(debug_view_),
            .gbuffer_motion     = view.motion_handle,
            .debug_target       = BindlessSet::kInvalid,
            .ui_transform       = f32vec4{0.0f},
            .ui_texture         = BindlessSet::kInvalid,
            .ui_sampler         = BindlessSet::kInvalid,
            .ui_encode_srgb     = 0,
            .debug_gain         = motion_gain_,
            .shadow_views       = buffers.shadow_views_handle,
            .shadow_matrices    = frames_[frame_].shadow_matrices_handle,
            .shadow_sampler     = shadow_sampler_handle_,
            .exposure_image     = BindlessSet::kInvalid,
            .exposure_histogram = exposure_histogram_handle_,
            .material_sampler   = material_sampler_handle_,
            .tonemap            = static_cast<u32>(tonemap_),
        };
    }

    gpu::Push Renderer::record_view(VkCommandBuffer command, View& view, Scene const& scene, bool timed)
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
            // Depth was also tested against by last frame's debug draw.
            entry[5] = {view.depth.handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, kCompute | kDepthTests, 0, kDepthTests,
                        kDepthWrite, VK_IMAGE_ASPECT_DEPTH_BIT};
            barrier(command, entry);
        }

        // Every pass draws from the one geometry pool: vertex and index
        // buffers are command buffer state, not pipeline state.
        geometry_.bind(command);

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

            // Last, behind everything already drawn, whose depth rejects
            // most of their pixels before they trace anything.
            if (view.impostor_draws > 0)
            {
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, impostor_pipeline_.handle());
                vkCmdDrawIndexedIndirect(command, resources.draws.handle(), view.gbuffer_draws * kDrawStride,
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
            // The debug draw after tonemap tests against it too, read-only.
            reads[5] = {view.depth.handle(), VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, kReadOnly,
                        kDepthStored, kDepthWrite,
                        kCompute | VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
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
        // Both shared by the views and rewritten by each. The ambient buffer
        // was read by the last view's lighting: write after read. Lighting's
        // own reads of it are ordered by the barrier after the cluster pass,
        // which covers every compute write before it.
        if (atmosphere_drawn_)
        {
            constexpr VkPipelineStageFlags2 kCompute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            constexpr VkAccessFlags2        kWrite   = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            constexpr VkAccessFlags2        kSampled = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

            VkMemoryBarrier2 const war = compute_to_compute(VK_ACCESS_2_SHADER_STORAGE_READ_BIT, kWrite);
            barrier(command, {}, span<VkMemoryBarrier2 const>{&war, 1});

            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, sky_ambient_pipeline_.handle());
            vkCmdPushConstants(command, sky_ambient_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
            vkCmdDispatch(command, 1, 1, 1);

            // Rewritten whole by each view, after the last view's apply pass
            // sampled it.
            if (view.sky_view_drawn)
            {
                Transition const to_storage[]{
                    {sky_view_lut_.handle(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, kCompute, 0, kCompute,
                     kWrite},
                };
                barrier(command, to_storage);

                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, sky_view_pipeline_.handle());
                vkCmdDispatch(command, groups(config::kSkyViewLutWidth, 8), groups(config::kSkyViewLutHeight, 8), 1);

                Transition const ready[]{
                    {sky_view_lut_.handle(), VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, kCompute,
                     kWrite, kCompute, kSampled},
                };
                barrier(command, ready);
            }
        }

        mark("sky ambient");

        // -- clusters ----------------------------------------------------------
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, cluster_pipeline_.handle());
        vkCmdPushConstants(command, cluster_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0,
                           sizeof(push), &push);
        vkCmdDispatch(command, groups(kClusterCount, 64), 1, 1);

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
        // Sky and aerial perspective over the lit HDR target, in place. The
        // exposure pass's barrier below orders what follows against it.
        if (atmosphere_drawn_)
        {
            VkMemoryBarrier2 const lit = compute_to_compute(
                VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
            barrier(command, {}, span<VkMemoryBarrier2 const>{&lit, 1});

            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, atmosphere_pipeline_.handle());
            vkCmdPushConstants(command, atmosphere_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
            vkCmdDispatch(command, groups(extent.width, 8), groups(extent.height, 8), 1);
        }

        mark("atmosphere");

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
        if (config::kAutoExposure)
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

    void Renderer::handoff(VkCommandBuffer command, View& view)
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
        if (config::kAutoExposure)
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

    void Renderer::record_tonemap(VkCommandBuffer command, View const& view, gpu::Push push, VkImageView target)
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
            if (wireframe_ != Wireframe::Off && main_.gbuffer_draws > 0)
            {
                geometry_.bind(command);
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, wire_pipeline_.handle());
                vkCmdPushConstants(command, wire_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
                vkCmdDrawIndexedIndirect(command, resources.draws.handle(), 0, main_.gbuffer_draws,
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
        // returns OutOfDate reuses this slot, and would rewind the staging
        // arena over copies it never recorded.
        // Geometry first, so objects draw as soon as they can, even untextured.
        staging_.begin(frame_);
        take_assets(assets);
        geometry_.stage(staging_, frame_);

        // After stage(), which frees what this slot retired last time round:
        // released now, a mesh is retired to this slot and freed when it next
        // comes round, once this frame and every one before it has finished.
        // Released before stage() it would be freed at once, under the
        // previous frame, which may still be drawing it.
        for (u32 const pool : released_pool_ids_)
        {
            geometry_.release(pool, frame_);
        }
        released_pool_ids_.clear();

        stream_textures(assets);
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

    void Renderer::shutdown()
    {
        if (device_ == nullptr)
        {
            return;
        }

        VkDevice const device = device_->handle();

        decoded_.clear();
        pending_uploads_.clear();
        staging_.shutdown();

        timestamps_.shutdown();

        gbuffer_pipeline_.shutdown();
        impostor_pipeline_.shutdown();
        shadow_pipeline_.shutdown();
        tonemap_pipeline_.shutdown();
        wire_pipeline_.shutdown();
        line_pipeline_.shutdown();
        cluster_pipeline_.shutdown();
        lighting_pipeline_.shutdown();
        debug_pipeline_.shutdown();
        histogram_pipeline_.shutdown();
        adapt_pipeline_.shutdown();
        transmittance_pipeline_.shutdown();
        multiscatter_pipeline_.shutdown();
        sky_ambient_pipeline_.shutdown();
        sky_view_pipeline_.shutdown();
        atmosphere_pipeline_.shutdown();
        taa_pipeline_.shutdown();

        transmittance_lut_.shutdown();
        multiscatter_lut_.shutdown();
        sky_view_lut_.shutdown();
        atmosphere_ambient_.shutdown();
        if (lut_sampler_ != VK_NULL_HANDLE)
        {
            vkDestroySampler(device, lut_sampler_, memory::vulkan_callbacks());
            lut_sampler_ = VK_NULL_HANDLE;
        }

        exposure_histogram_.shutdown();
        capture_buffer_.shutdown();

        geometry_.shutdown();
        meshes_.clear();
        textures_.clear();
        white_srgb_.shutdown();
        white_unorm_.shutdown();

        if (material_sampler_ != VK_NULL_HANDLE)
        {
            vkDestroySampler(device, material_sampler_, memory::vulkan_callbacks());
            material_sampler_ = VK_NULL_HANDLE;
        }

        for (FrameResources& resources : frames_)
        {
            resources.shadow_matrices.shutdown();
            resources.shadow_draws.shutdown();
            resources.terrain.shutdown();
            resources.debug_lines.shutdown();
        }

        for (Image& map : shadow_maps_)
        {
            map.shutdown();
        }

        if (shadow_sampler_ != VK_NULL_HANDLE)
        {
            vkDestroySampler(device, shadow_sampler_, memory::vulkan_callbacks());
            shadow_sampler_ = VK_NULL_HANDLE;
        }

        cluster_counts_.shutdown();
        cluster_lights_.shutdown();

        shutdown_view(main_);
        shutdown_view(sensor_);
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
