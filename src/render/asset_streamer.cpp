#include "core/pch.hpp"

#include "render/asset_streamer.hpp"

#include "core/log.hpp"
#include "core/memory.hpp"
#include "config/render.hpp"
#include "config/streaming_sizes.hpp"
#include "render/gpu_types.hpp"
#include "vulkan/allocator.hpp"
#include "vulkan/device.hpp"

#include <algorithm>
#include <cstring>

namespace encke
{
    bool AssetStreamer::init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless,
                             u32 frames_in_flight)
    {
        allocator_ = &allocator;
        device_    = &device;
        bindless_  = &bindless;

        if (!geometry_.init(allocator, device, config::kGeometryVertexCapacity,
                            config::kGeometryIndexCapacity, frames_in_flight))
        {
            return false;
        }
        terrain_vertices_handle_ =
            bindless_->add_storage_buffer(geometry_.terrain_buffer().handle(), geometry_.terrain_buffer().size());

        return create_material_resources(frames_in_flight);
    }

    bool AssetStreamer::create_material_resources(u32 frames_in_flight)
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
            .maxAnisotropy           = std::min(config::render().max_anisotropy,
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
        material_sampler_handle_ = bindless_->add_sampler(material_sampler_);

        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;

        array<u8, 4> const white{{255, 255, 255, 255}};
        if (!white_srgb_.init(*allocator_, *device_, {VK_FORMAT_R8G8B8A8_SRGB, "white srgb"}, 1, 1,
                              white) ||
            !white_unorm_.init(*allocator_, *device_, {VK_FORMAT_R8G8B8A8_UNORM, "white unorm"}, 1,
                               1, white))
        {
            return false;
        }
        white_srgb_handle_  = bindless_->add_sampled_image(white_srgb_.view(), read_only);
        white_unorm_handle_ = bindless_->add_sampled_image(white_unorm_.view(), read_only);

        return staging_.init(*allocator_, config::kStagingBytesPerFrame, frames_in_flight);
    }

    void AssetStreamer::stream(AssetManager& assets, u32 slot)
    {
        // Geometry first, so objects draw as soon as they can, even untextured.
        staging_.begin(slot);
        take_assets(assets);
        geometry_.stage(staging_, slot);

        // After stage(), which frees what this slot retired last time round:
        // released now, a mesh is retired to this slot and freed when it next
        // comes round, once this frame and every one before it has finished.
        // Released before stage() it would be freed at once, under the
        // previous frame, which may still be drawing it.
        for (u32 const pool : released_pool_ids_)
        {
            geometry_.release(pool, slot);
        }
        released_pool_ids_.clear();

        stream_textures(assets);
    }

    void AssetStreamer::take_assets(AssetManager& assets)
    {
        // Releases before additions: a released slot may be reused by a mesh
        // added in the same frame, which would overwrite what it points at.
        // The pool ids are only handed back after this frame's stage(); see
        // stream().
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

    GeometryPool::Range const* AssetStreamer::mesh_range(MeshHandle handle) const
    {
        if (!handle || handle.index >= meshes_.size())
        {
            return nullptr;
        }
        MeshSlot const& slot = meshes_[handle.index];
        return slot.taken && slot.generation == handle.generation ? &geometry_.range(slot.pool)
                                                                  : nullptr;
    }

    u32 AssetStreamer::sampled(TextureHandle handle) const
    {
        bool const here = handle && handle.index < textures_.size() && textures_[handle.index] != nullptr &&
                          textures_[handle.index]->generation == handle.generation;
        return here ? textures_[handle.index]->sampled : BindlessSet::kInvalid;
    }

    optional<AssetStreamer::MaterialTextures> AssetStreamer::material_textures(MaterialAsset const& material,
                                                                               AssetManager const& assets) const
    {
        // Albedo and ORM are always sampled once an object is textured, so
        // one left out is white; the others are skipped.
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

        MaterialTextures const handles{
            .maps =
                u32vec4{
                    sampled(material.albedo, white_srgb_handle_),
                    sampled(material.normal, gpu::kNoTexture),
                    sampled(material.orm, white_unorm_handle_),
                    sampled(material.emission, gpu::kNoTexture),
                },
            .second_uv_occlusion = sampled(material.second_uv_occlusion, gpu::kNoTexture),
        };
        return pending ? nullopt : optional<MaterialTextures>{handles};
    }

    bool AssetStreamer::cuts_holes(MaterialHandle handle, AssetManager const& assets) const
    {
        MaterialAsset const* const material = assets.material(handle);
        return material != nullptr && material->cutout.has_value() &&
               material_textures(*material, assets).has_value();
    }

    void AssetStreamer::stream_textures(AssetManager const& assets)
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
            texture.sampled = bindless_->add_sampled_image(texture.texture.view(), read_only);
            log::info("texture %s streamed in", name);
        }

        decoded_.erase(decoded_.begin(), decoded_.begin() + static_cast<std::ptrdiff_t>(done));
    }

    void AssetStreamer::record(VkCommandBuffer command)
    {
        geometry_.record(command);

        for (PendingUpload const& upload : pending_uploads_)
        {
            upload.texture->record_upload(command, upload.buffer, upload.offset);
        }
        pending_uploads_.clear();
    }

    void AssetStreamer::shutdown()
    {
        if (device_ == nullptr)
        {
            return;
        }

        decoded_.clear();
        pending_uploads_.clear();
        staging_.shutdown();

        geometry_.shutdown();
        meshes_.clear();
        textures_.clear();
        white_srgb_.shutdown();
        white_unorm_.shutdown();

        if (material_sampler_ != VK_NULL_HANDLE)
        {
            vkDestroySampler(device_->handle(), material_sampler_, memory::vulkan_callbacks());
            material_sampler_ = VK_NULL_HANDLE;
        }

        bindless_  = nullptr;
        device_    = nullptr;
        allocator_ = nullptr;
    }
}
