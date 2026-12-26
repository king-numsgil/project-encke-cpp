#pragma once

#include "config/render_sizes.hpp"
#include "config/shadow_sizes.hpp"
#include "render/gpu_types.hpp"
#include "render/pipeline.hpp"
#include "render/shadows.hpp"
#include "vulkan/bindless.hpp"
#include "vulkan/buffer.hpp"
#include "vulkan/image.hpp"

namespace encke
{
    class AssetManager;
    class AssetStreamer;
    class VulkanAllocator;
    class VulkanDevice;

    // The shadow maps, depth only: the sun's cascades, the planet's, the chosen
    // ships', then the chosen spot lights'. Planned once a frame from the main
    // camera (render/shadows); every view looks its pixels up in the same maps.
    // One with nothing in it is not drawn.
    class ShadowPass
    {
    public:
        bool init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless);
        void shutdown();

        // Fits this frame's maps, then writes each one's casters into the
        // slot's buffers.
        void upload(RenderList const& list, AssetManager const& assets, AssetStreamer const& streamer, f64 aspect,
                    u32 slot);

        // Every map drawn, and left readable by every view's lighting, in
        // compute. Binds the geometry pool.
        void record(VkCommandBuffer command, gpu::Push const& push, AssetStreamer const& streamer, u32 slot);

        ShadowPlan const& plan() const { return plan_; }

        // Bindless: a map, sampled; the comparison sampler; and the slot's
        // f32mat4 per (shadow view, object).
        u32 map_handle(u32 view) const { return map_handles_[view]; }
        u32 sampler_handle() const { return sampler_handle_; }
        u32 matrices_handle(u32 slot) const { return frames_[slot].matrices_handle; }

    private:
        // Rewritten by the CPU every frame, so one set per frame in flight.
        struct FrameBuffers
        {
            Buffer matrices;

            // VkDrawIndexedIndirectCommand: shadow view v's casters at
            // v * kMaxObjects, those with holes after the rest.
            Buffer draws;

            u32 matrices_handle = BindlessSet::kInvalid;
        };

        bool create_maps(VulkanAllocator const& allocator, BindlessSet& bindless);

        VulkanDevice const* device_ = nullptr;

        array<FrameBuffers, config::kFramesInFlight> frames_;

        // In the plan's order; fixed size, so not rebuilt on resize.
        // Single-copy like the G-buffer: each frame's entry barrier waits on
        // the previous frame's compute reads.
        array<Image, config::kShadowViewCount> maps_;
        array<u32, config::kShadowViewCount>   map_handles_{};
        VkSampler                              sampler_        = VK_NULL_HANDLE;
        u32                                    sampler_handle_ = BindlessSet::kInvalid;

        // This frame's shadow views, and how many casters upload() wrote for
        // each. Read by record().
        ShadowPlan                           plan_;
        array<u32, config::kShadowViewCount> draws_{};
        array<u32, config::kShadowViewCount> cutout_draws_{};

        // Scratch for upload(): which objects have holes, and one map's draws
        // of them.
        vector<u8>                           has_holes_;
        vector<VkDrawIndexedIndirectCommand> cutout_order_;

        GraphicsPipeline pipeline_;
        // With a fragment stage, to cut the holes, and nothing culled.
        GraphicsPipeline cutout_pipeline_;
    };
}
