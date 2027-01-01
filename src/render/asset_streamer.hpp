#pragma once

#include "assets/asset_manager.hpp"
#include "render/geometry_pool.hpp"
#include "vulkan/bindless.hpp"
#include "vulkan/staging.hpp"
#include "vulkan/texture.hpp"

#include <memory>

namespace encke
{
    class VulkanAllocator;
    class VulkanDevice;

    // The GPU side of the AssetManager: takes what it has made Ready, streams
    // it in within the frame's staging budget, and says which geometry range
    // and textures a handle has once they have landed. Materials are the
    // AssetManager's and have no GPU state: each frame reads which textures a
    // material names and whether they are here.
    class AssetStreamer
    {
    public:
        bool init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless,
                  u32 frames_in_flight);
        void shutdown();

        // Takes and stages this frame's uploads. After the slot's fence and
        // the acquire: a frame that returns OutOfDate reuses this slot, and
        // would rewind the staging arena over copies it never recorded.
        void stream(AssetManager& assets, u32 slot);

        // Records the copies stream() staged. First in the frame, outside
        // any rendering scope.
        void record(VkCommandBuffer command);

        // Everything taken has been uploaded.
        bool idle() const { return decoded_.empty() && geometry_.idle(); }

        GeometryPool const& geometry() const { return geometry_; }

        // The pool range of a mesh handle, or null if the handle is stale or
        // its mesh has not been taken. Not necessarily resident yet.
        GeometryPool::Range const* mesh_range(MeshHandle handle) const;

        // The bindless handle of a texture that has landed, or kInvalid.
        u32 sampled(TextureHandle handle) const;

        // The bindless handles a material samples: `maps` as
        // gpu::Object::textures, and its second_uv_occlusion, or kNoTexture.
        struct MaterialTextures
        {
            u32vec4 maps;
            u32     second_uv_occlusion;
        };

        // Once every texture it names has landed or failed; nullopt before.
        optional<MaterialTextures> material_textures(MaterialAsset const& material, AssetManager const& assets) const;

        // Whether a material's holes are to be cut this frame: it has some, and
        // its maps are here to say where. Solid until then.
        bool cuts_holes(MaterialHandle handle, AssetManager const& assets) const;

        // Bindless: the sampler every material texture is read with, and the
        // pool's TerrainVertex stream.
        u32 material_sampler() const { return material_sampler_handle_; }
        u32 terrain_vertices() const { return terrain_vertices_handle_; }

    private:
        // A texture asset on the GPU, streamed in once and read-only after,
        // so unlike the renderer's targets it needs no per-frame barriers.
        struct GpuTexture
        {
            u32     generation = 0;   // of the handle it was made for
            Texture texture;
            u32     sampled = BindlessSet::kInvalid;
        };

        // GPU state by asset handle index, checked against the handle's
        // generation. A mesh's pool id is not its handle index: the pool
        // reuses ids on its own terms.
        struct MeshSlot
        {
            u32 generation = 0;
            u32 pool       = 0;
            bool taken     = false;
        };

        // Textures taken from the asset manager wait in decoded_ until the
        // budget has room; pending_uploads_ are this frame's staged copies.
        struct PendingUpload
        {
            Texture const* texture = nullptr;
            VkBuffer       buffer  = VK_NULL_HANDLE;
            VkDeviceSize   offset  = 0;
        };

        bool create_material_resources(u32 frames_in_flight);

        // Takes what `assets` has made Ready: meshes into the geometry pool,
        // textures onto the streaming queue. Before the pool stages.
        void take_assets(AssetManager& assets);

        // Within this frame's staging budget, creates the queued textures
        // and stages their texels.
        void stream_textures(AssetManager const& assets);

        VulkanAllocator const* allocator_ = nullptr;
        VulkanDevice const*    device_    = nullptr;
        BindlessSet*           bindless_  = nullptr;

        StagingArena                       staging_;
        vector<AssetManager::ReadyTexture> decoded_;
        vector<PendingUpload>              pending_uploads_;

        // Texture is not movable, hence the pointers; null until a texture
        // has been uploaded.
        GeometryPool                        geometry_;
        u32                                 terrain_vertices_handle_ = BindlessSet::kInvalid;
        vector<MeshSlot>                    meshes_;
        vector<u32>                         released_pool_ids_;   // handed back after stage()
        vector<std::unique_ptr<GpuTexture>> textures_;
        VkSampler                           material_sampler_        = VK_NULL_HANDLE;
        u32                                 material_sampler_handle_ = BindlessSet::kInvalid;

        // 1x1 white, standing in for a glTF material's missing albedo or
        // ORM map so its factors alone decide.
        Texture white_srgb_;
        Texture white_unorm_;
        u32     white_srgb_handle_  = BindlessSet::kInvalid;
        u32     white_unorm_handle_ = BindlessSet::kInvalid;
    };
}
