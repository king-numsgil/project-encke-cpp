#include "core/pch.hpp"

#include "render/atmosphere_pass.hpp"

#include "core/log.hpp"
#include "core/memory.hpp"
#include "render/commands.hpp"
#include "config/atmosphere_sizes.hpp"
#include "config/render.hpp"
#include "vulkan/allocator.hpp"
#include "vulkan/device.hpp"

#include <cmath>

namespace encke
{
    bool AtmospherePass::init(VulkanAllocator const& allocator, VulkanDevice const& device, BindlessSet& bindless)
    {
        device_ = &device;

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

        VkResult const result = vkCreateSampler(device.handle(), &info, memory::vulkan_callbacks(), &lut_sampler_);
        if (result != VK_SUCCESS)
        {
            log::vk_error("vkCreateSampler (atmosphere LUTs)", result);
            return false;
        }
        lut_sampler_handle_ = bindless.add_sampler(lut_sampler_);

        VkImageUsageFlags const usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        if (!transmittance_lut_.init(allocator, device,
                                     {VK_FORMAT_R16G16B16A16_SFLOAT, usage, VK_IMAGE_ASPECT_COLOR_BIT,
                                      "transmittance LUT"},
                                     VkExtent2D{config::kTransmittanceLutWidth, config::kTransmittanceLutHeight}) ||
            !multiscatter_lut_.init(allocator, device,
                                    {VK_FORMAT_R16G16B16A16_SFLOAT, usage, VK_IMAGE_ASPECT_COLOR_BIT,
                                     "multiple scattering LUT"},
                                    VkExtent2D{config::kMultiscatterLutSize, config::kMultiscatterLutSize}) ||
            !sky_view_lut_.init(allocator, device,
                                {VK_FORMAT_R16G16B16A16_SFLOAT, usage, VK_IMAGE_ASPECT_COLOR_BIT, "sky-view LUT"},
                                VkExtent2D{config::kSkyViewLutWidth, config::kSkyViewLutHeight}) ||
            // The sky's radiance, the ground's, the planet's.
            !ambient_.init_device(allocator, device, 3 * sizeof(f32vec4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT))
        {
            return false;
        }

        VkImageLayout const read_only = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
        transmittance_storage_handle_ = bindless.add_storage_image(transmittance_lut_.view());
        transmittance_sampled_handle_ = bindless.add_sampled_image(transmittance_lut_.view(), read_only);
        multiscatter_storage_handle_  = bindless.add_storage_image(multiscatter_lut_.view());
        multiscatter_sampled_handle_  = bindless.add_sampled_image(multiscatter_lut_.view(), read_only);
        sky_view_storage_handle_      = bindless.add_storage_image(sky_view_lut_.view());
        sky_view_sampled_handle_      = bindless.add_sampled_image(sky_view_lut_.view(), read_only);
        ambient_handle_               = bindless.add_writable_buffer(ambient_.handle(), ambient_.size());

        auto const pipeline = [&](char const* entry) {
            return ComputePipeline::Config{
                .spirv_name         = "atmosphere.spv",
                .entry              = entry,
                .set_layout         = bindless.layout(),
                .push_constant_size = sizeof(gpu::Push),
            };
        };
        return transmittance_pipeline_.init(device, pipeline("transmittance_main")) &&
               multiscatter_pipeline_.init(device, pipeline("multiscatter_main")) &&
               ambient_pipeline_.init(device, pipeline("ambient_main")) &&
               sky_view_pipeline_.init(device, pipeline("sky_view_main")) &&
               apply_pipeline_.init(device, pipeline("apply_main"));
    }

    void AtmospherePass::plan(optional<AtmosphereView> const& air)
    {
        // The LUTs hold the air alone, not where it is.
        drawn_ = air.has_value();
        if (drawn_)
        {
            bool const same = lut_air_.has_value() && lut_air_->radius == air->radius &&
                              lut_air_->ground_albedo == air->ground_albedo &&
                              lut_air_->atmosphere == air->atmosphere;
            if (!same)
            {
                lut_air_      = air;
                rebuild_luts_ = true;
            }
        }
    }

    gpu::Atmosphere AtmospherePass::describe(AtmosphereView const& air, Surroundings const& surroundings,
                                             f64mat4 const& view, f64vec3 const& camera) const
    {
        // In kilometres, its centre through the view in f64 and the camera's
        // altitude over it differenced in f64, where f32 would lose metres.
        Atmosphere const& gas  = air.atmosphere;
        constexpr f64     kPi  = 3.14159265358979323846;
        constexpr f64     kKm  = 1e-3;
        constexpr f32     kPer = 1e3f;   // per metre -> per kilometre

        f64vec3 const centre   = f64vec3{view * f64vec4{air.centre, 1.0}} * kKm;
        f64 const     altitude = (glm::length(camera - air.centre) - air.radius) * kKm;
        f64 const     sun_cos  = std::cos(config::render().sun_angular_radius);

        return gpu::Atmosphere{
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
                                      ambient_handle_, sky_view_storage_handle_},
            .sky_view       = u32vec4{sky_view_sampled_handle_, altitude < gas.height * kKm ? 1u : 0u, 0u, 0u},
        };
    }

    u32vec4 AtmospherePass::frame_handles(u32 buffer) const
    {
        return u32vec4{buffer, transmittance_sampled_handle_, multiscatter_sampled_handle_, lut_sampler_handle_};
    }

    void AtmospherePass::record_luts(VkCommandBuffer command, gpu::Push const& push)
    {
        // Sampled by earlier frames' lighting and apply passes, all compute,
        // and read-only between rebuilds. Multiple scattering reads
        // transmittance, so the two are built in turn.
        if (!drawn_ || !rebuild_luts_)
        {
            return;
        }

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

    void AtmospherePass::record_sky(VkCommandBuffer command, gpu::Push const& push, bool sky_view)
    {
        // Both shared by the views and rewritten by each. The ambient buffer
        // was read by the last view's lighting: write after read. Lighting's
        // own reads of it are ordered by the barrier after the cluster pass,
        // which covers every compute write before it.
        if (!drawn_)
        {
            return;
        }

        constexpr VkPipelineStageFlags2 kCompute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        constexpr VkAccessFlags2        kWrite   = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        constexpr VkAccessFlags2        kSampled = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

        VkMemoryBarrier2 const war = compute_to_compute(VK_ACCESS_2_SHADER_STORAGE_READ_BIT, kWrite);
        barrier(command, {}, span<VkMemoryBarrier2 const>{&war, 1});

        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, ambient_pipeline_.handle());
        vkCmdPushConstants(command, ambient_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
        vkCmdDispatch(command, 1, 1, 1);

        // Rewritten whole by each view, after the last view's apply pass
        // sampled it.
        if (sky_view)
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

    void AtmospherePass::record_apply(VkCommandBuffer command, gpu::Push const& push, VkExtent2D extent)
    {
        // The exposure pass's barrier orders what follows against it.
        if (!drawn_)
        {
            return;
        }

        VkMemoryBarrier2 const lit = compute_to_compute(
            VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
            VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
        barrier(command, {}, span<VkMemoryBarrier2 const>{&lit, 1});

        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, apply_pipeline_.handle());
        vkCmdPushConstants(command, apply_pipeline_.layout(), VK_SHADER_STAGE_ALL, 0, sizeof(push), &push);
        vkCmdDispatch(command, groups(extent.width, 8), groups(extent.height, 8), 1);
    }

    void AtmospherePass::shutdown()
    {
        if (device_ == nullptr)
        {
            return;
        }

        transmittance_pipeline_.shutdown();
        multiscatter_pipeline_.shutdown();
        ambient_pipeline_.shutdown();
        sky_view_pipeline_.shutdown();
        apply_pipeline_.shutdown();

        transmittance_lut_.shutdown();
        multiscatter_lut_.shutdown();
        sky_view_lut_.shutdown();
        ambient_.shutdown();
        if (lut_sampler_ != VK_NULL_HANDLE)
        {
            vkDestroySampler(device_->handle(), lut_sampler_, memory::vulkan_callbacks());
            lut_sampler_ = VK_NULL_HANDLE;
        }
        device_ = nullptr;
    }
}
