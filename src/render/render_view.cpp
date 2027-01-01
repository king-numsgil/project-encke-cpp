#include "core/pch.hpp"

#include "render/render_view.hpp"

#include "config/shadow_sizes.hpp"

#include "render/formats.hpp"
#include "render/gpu_types.hpp"
#include "vulkan/allocator.hpp"
#include "vulkan/device.hpp"

namespace encke
{
    using config::kMaxLights;
    using config::kMaxObjects;
    using config::kShadowViewCount;

    bool RenderView::create(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless,
                            VkExtent2D size)
    {
        VkImageUsageFlags const attachment_sampled =
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VkImageUsageFlags const storage_sampled = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

        extent = size;
        for (Image& image : history)
        {
            if (!image.init(allocator, device, {kHdrFormat, storage_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "TAA history"},
                            extent))
            {
                return false;
            }
        }

        bool const images =
            albedo.init(allocator, device,
                        {kAlbedoFormat, attachment_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "gbuffer albedo"}, extent) &&
            normal.init(allocator, device,
                        {kNormalFormat, attachment_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "gbuffer normal"}, extent) &&
            material.init(allocator, device,
                          {kMaterialFormat, attachment_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "gbuffer material"},
                          extent) &&
            motion.init(allocator, device,
                        {kMotionFormat, attachment_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "gbuffer motion"}, extent) &&
            depth.init(allocator, device,
                       {kDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_DEPTH_BIT, "depth"},
                       extent) &&
            hdr.init(allocator, device,
                     {kHdrFormat, attachment_sampled | VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_ASPECT_COLOR_BIT, "hdr"},
                     extent) &&
            exposure_image.init(allocator, device,
                                {VK_FORMAT_R32_SFLOAT, storage_sampled, VK_IMAGE_ASPECT_COLOR_BIT, "exposure"},
                                VkExtent2D{1, 1});
        if (!images)
        {
            return false;
        }

        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
        albedo_handle      = bindless.add_sampled_image(albedo.view(), read_only);
        normal_handle      = bindless.add_sampled_image(normal.view(), read_only);
        material_handle    = bindless.add_sampled_image(material.view(), read_only);
        motion_handle      = bindless.add_sampled_image(motion.view(), read_only);
        depth_handle       = bindless.add_sampled_image(depth.view(), read_only);
        hdr_sampled_handle = bindless.add_sampled_image(hdr.view(), read_only);
        hdr_storage_handle = bindless.add_storage_image(hdr.view());
        for (size_t index = 0; index < history.size(); ++index)
        {
            history_sampled_handles[index] = bindless.add_sampled_image(history[index].view(), read_only);
            history_storage_handles[index] = bindless.add_storage_image(history[index].view());
        }
        exposure_storage_handle = bindless.add_storage_image(exposure_image.view());
        exposure_sampled_handle = bindless.add_sampled_image(exposure_image.view(), read_only);

        VkBufferUsageFlags const storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        for (ViewBuffers& slot : buffers)
        {
            if (!slot.frame.init_mapped(allocator, sizeof(gpu::Frame), storage) ||
                !slot.objects.init_mapped(allocator, kMaxObjects * sizeof(gpu::Object), storage) ||
                !slot.lights.init_mapped(allocator, kMaxLights * sizeof(gpu::Light), storage) ||
                !slot.shadow_views.init_mapped(allocator, kShadowViewCount * sizeof(gpu::ShadowView), storage) ||
                !slot.atmosphere.init_mapped(allocator, sizeof(gpu::Atmosphere), storage) ||
                !slot.plumes.init_mapped(allocator, config::kMaxPlumes * sizeof(gpu::Plume), storage) ||
                !slot.draws.init_mapped(allocator, kMaxObjects * sizeof(VkDrawIndexedIndirectCommand),
                                        VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT))
            {
                return false;
            }
            slot.frame_handle        = bindless.add_storage_buffer(slot.frame.handle(), slot.frame.size());
            slot.objects_handle      = bindless.add_storage_buffer(slot.objects.handle(), slot.objects.size());
            slot.lights_handle       = bindless.add_storage_buffer(slot.lights.handle(), slot.lights.size());
            slot.shadow_views_handle = bindless.add_storage_buffer(slot.shadow_views.handle(), slot.shadow_views.size());
            slot.atmosphere_handle   = bindless.add_storage_buffer(slot.atmosphere.handle(), slot.atmosphere.size());
            slot.plumes_handle       = bindless.add_storage_buffer(slot.plumes.handle(), slot.plumes.size());
        }
        return true;
    }

    bool RenderView::resize(BindlessSet& bindless, VkExtent2D size)
    {
        extent = size;
        if (!albedo.resize(extent) || !normal.resize(extent) || !material.resize(extent) ||
            !motion.resize(extent) || !depth.resize(extent) || !hdr.resize(extent) ||
            !history[0].resize(extent) || !history[1].resize(extent))
        {
            return false;
        }

        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
        bindless.update_sampled_image(albedo_handle, albedo.view(), read_only);
        bindless.update_sampled_image(normal_handle, normal.view(), read_only);
        bindless.update_sampled_image(material_handle, material.view(), read_only);
        bindless.update_sampled_image(motion_handle, motion.view(), read_only);
        bindless.update_sampled_image(depth_handle, depth.view(), read_only);
        bindless.update_sampled_image(hdr_sampled_handle, hdr.view(), read_only);
        bindless.update_storage_image(hdr_storage_handle, hdr.view());
        for (size_t index = 0; index < history.size(); ++index)
        {
            bindless.update_sampled_image(history_sampled_handles[index], history[index].view(), read_only);
            bindless.update_storage_image(history_storage_handles[index], history[index].view());
        }
        history_valid = false;
        return true;
    }

    void RenderView::shutdown()
    {
        albedo.shutdown();
        normal.shutdown();
        material.shutdown();
        motion.shutdown();
        depth.shutdown();
        hdr.shutdown();
        for (Image& image : history)
        {
            image.shutdown();
        }
        exposure_image.shutdown();
        for (ViewBuffers& slot : buffers)
        {
            slot.frame.shutdown();
            slot.objects.shutdown();
            slot.lights.shutdown();
            slot.shadow_views.shutdown();
            slot.atmosphere.shutdown();
            slot.plumes.shutdown();
            slot.draws.shutdown();
        }
    }
}
