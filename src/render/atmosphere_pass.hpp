#pragma once

#include "render/gpu_types.hpp"
#include "render/pipeline.hpp"
#include "vulkan/bindless.hpp"
#include "vulkan/buffer.hpp"
#include "vulkan/image.hpp"
#include "world/bodies.hpp"

namespace encke
{
    class VulkanAllocator;
    class VulkanDevice;

    // The atmosphere (shaders/atmosphere.slang). The LUTs depend on the air
    // alone, so they are rebuilt only when the atmosphere the camera sees
    // changes, and stay in READ_ONLY_OPTIMAL between; each is registered
    // twice, storage for its build, sampled for its readers. The ambient
    // buffer is written each frame by the ambient pass and read by lighting,
    // both compute. Every view shares all of it, one after the other.
    class AtmospherePass
    {
    public:
        bool init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless);
        void shutdown();

        // This frame's air, or none. Before anything below.
        void plan(optional<AtmosphereView> const& air);

        // Whether this frame has an atmosphere.
        bool drawn() const { return drawn_; }

        // What a view at `camera` reads of `air`, through `view` in f64.
        // sky_view.y is 1 where the camera is in the air, and then the view
        // needs the sky-view LUT built.
        gpu::Atmosphere describe(AtmosphereView const& air, Surroundings const& surroundings, f64mat4 const& view,
                                 f64vec3 const& camera) const;

        // gpu::Frame::atmosphere, with `buffer` the view's gpu::Atmosphere,
        // or kNoAtmosphere.
        u32vec4 frame_handles(u32 buffer) const;

        // Linear and clamped, for the LUTs and whatever else wants one.
        u32 clamped_sampler() const { return lut_sampler_handle_; }

        // The transmittance and multiple-scattering LUTs, if the air changed.
        void record_luts(VkCommandBuffer command, gpu::Push const& push);

        // A view's ambient, and with `sky_view` its sky-view LUT. After its
        // G-buffer, before its lighting.
        void record_sky(VkCommandBuffer command, gpu::Push const& push, bool sky_view);

        // Sky and aerial perspective over the lit HDR target, in place.
        void record_apply(VkCommandBuffer command, gpu::Push const& push, VkExtent2D extent);

    private:
        VulkanDevice const* device_ = nullptr;

        Image     transmittance_lut_;
        Image     multiscatter_lut_;
        Image     sky_view_lut_;   // rebuilt by every view in the air
        u32       sky_view_storage_handle_ = BindlessSet::kInvalid;
        u32       sky_view_sampled_handle_ = BindlessSet::kInvalid;
        u32       transmittance_storage_handle_ = BindlessSet::kInvalid;
        u32       transmittance_sampled_handle_ = BindlessSet::kInvalid;
        u32       multiscatter_storage_handle_  = BindlessSet::kInvalid;
        u32       multiscatter_sampled_handle_  = BindlessSet::kInvalid;
        VkSampler lut_sampler_                  = VK_NULL_HANDLE;
        u32       lut_sampler_handle_           = BindlessSet::kInvalid;
        Buffer    ambient_;
        u32       ambient_handle_ = BindlessSet::kInvalid;

        // What the LUTs were built for; nullopt until they first are.
        optional<AtmosphereView> lut_air_;
        bool                     drawn_        = false;
        bool                     rebuild_luts_ = false;
        bool                     luts_built_   = false;   // in READ_ONLY_OPTIMAL, else UNDEFINED

        ComputePipeline transmittance_pipeline_;
        ComputePipeline multiscatter_pipeline_;
        ComputePipeline ambient_pipeline_;
        ComputePipeline sky_view_pipeline_;
        ComputePipeline apply_pipeline_;
    };
}
