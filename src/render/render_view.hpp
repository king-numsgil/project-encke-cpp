#pragma once

#include "config/render_sizes.hpp"
#include "vulkan/bindless.hpp"
#include "vulkan/buffer.hpp"
#include "vulkan/image.hpp"

namespace encke
{
    class VulkanAllocator;
    class VulkanDevice;

    // A view's own per-frame buffers, one set per frame in flight: all
    // of them in its view space.
    struct ViewBuffers
    {
        Buffer frame;
        Buffer objects;
        Buffer lights;
        Buffer shadow_views;
        Buffer atmosphere;   // gpu::Atmosphere
        Buffer plumes;       // gpu::Plume, kMaxPlumes

        // VkDrawIndexedIndirectCommand: the G-buffer's, then those with
        // holes, then impostors.
        Buffer draws;

        u32 frame_handle        = BindlessSet::kInvalid;
        u32 objects_handle      = BindlessSet::kInvalid;
        u32 lights_handle       = BindlessSet::kInvalid;
        u32 shadow_views_handle = BindlessSet::kInvalid;
        u32 atmosphere_handle   = BindlessSet::kInvalid;
        u32 plumes_handle       = BindlessSet::kInvalid;
    };

    // One camera's frame through the pipeline, G-buffer to exposure:
    // its targets, its buffers, and what it keeps from frame to frame.
    // The main view is the swapchain's size and goes on to tonemap into
    // it; the sensor view is config::kSensorWidth by kSensorHeight and
    // tonemaps into the display image view screens sample. Shadow maps,
    // the atmosphere's LUTs, the cluster lists and the exposure histogram
    // are shared, used by one view after the other.
    struct RenderView
    {
        bool create(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless,
                    VkExtent2D size);
        // The caller waits for idle. Discards the history.
        bool resize(BindlessSet& bindless, VkExtent2D size);
        void shutdown();

        VkExtent2D extent{0, 0};

        Image albedo;
        Image normal;
        Image material;
        Image motion;
        Image depth;
        Image hdr;

        u32 albedo_handle      = BindlessSet::kInvalid;
        u32 normal_handle      = BindlessSet::kInvalid;
        u32 material_handle    = BindlessSet::kInvalid;
        u32 motion_handle      = BindlessSet::kInvalid;
        u32 depth_handle       = BindlessSet::kInvalid;
        u32 hdr_storage_handle = BindlessSet::kInvalid;
        u32 hdr_sampled_handle = BindlessSet::kInvalid;

        array<ViewBuffers, config::kFramesInFlight> buffers;

        // Last drawn frame's world transforms, for motion vectors: each
        // object's by entity, and the camera's view and projection. A
        // new entity has none and moves nowhere on its first frame.
        // Rebuilt each frame from the objects drawn (current_models is
        // the one being filled), so destroyed entities drop out.
        entt::storage<f64mat4> previous_models;
        entt::storage<f64mat4> current_models;
        optional<f64mat4>      previous_view;
        f64mat4                previous_projection{1.0};

        // TAA (shaders/taa.slang). Two history images, taken in turn:
        // each frame resolves into one while reading the other, then
        // exposure and tonemap read the one just written in HDR's
        // place. The one read was left READ_ONLY_OPTIMAL by the frame
        // that wrote it. `jitter_index` counts frames since the history
        // was last discarded, so the jitter sequence restarts with it.
        array<Image, 2> history;
        array<u32, 2>   history_storage_handles{{BindlessSet::kInvalid, BindlessSet::kInvalid}};
        array<u32, 2>   history_sampled_handles{{BindlessSet::kInvalid, BindlessSet::kInvalid}};
        u32             history_write = 0;
        bool            history_valid = false;
        u32             jitter_index  = 0;

        // Auto-exposure's state: a 1x1 EV100 that persists across
        // frames, registered twice like HDR, because compute writes it
        // in GENERAL and tonemap samples it in READ_ONLY_OPTIMAL.
        Image exposure_image;
        u32   exposure_storage_handle = BindlessSet::kInvalid;
        u32   exposure_sampled_handle = BindlessSet::kInvalid;
        bool  exposure_written        = false;   // image holds a value, in READ_ONLY_OPTIMAL

        // How many indirect draws the upload wrote; read when recording.
        u32  gbuffer_draws  = 0;
        u32  cutout_draws   = 0;
        u32  impostor_draws = 0;
        bool sky_view_drawn = false;   // the camera is in the air
    };
}
