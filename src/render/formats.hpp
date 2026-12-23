#pragma once

// The formats of the renderer's own images, which its pipelines are built
// against too.
namespace encke
{
    // -- G-buffer layout ----------------------------------------------------
    // Mirrored by the SV_Target order in shaders/gbuffer.slang.

    inline constexpr VkFormat kAlbedoFormat   = VK_FORMAT_R8G8B8A8_SRGB;       // albedo | ao
    inline constexpr VkFormat kNormalFormat   = VK_FORMAT_R16G16_UNORM;        // octahedral
    inline constexpr VkFormat kMaterialFormat = VK_FORMAT_R8G8_UNORM;          // rough | metal
    inline constexpr VkFormat kMotionFormat   = VK_FORMAT_R16G16_SFLOAT;       // uv prev - cur
    inline constexpr VkFormat kHdrFormat      = VK_FORMAT_R16G16B16A16_SFLOAT; // light accum

    // Visualisations: storage-writable (no sRGB format is), and linear, as
    // the UI expects every texture it samples to be.
    inline constexpr VkFormat kDebugFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

    inline constexpr VkFormat kGBufferFormats[]{
        kAlbedoFormat, kNormalFormat, kMaterialFormat, kMotionFormat, kHdrFormat,
    };

    // Reversed-Z. Near maps to 1.0, infinity to 0.0; clear to the far
    // value and test GREATER. See CLAUDE.md -- all four must agree.
    inline constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;
    inline constexpr f32      kClearDepth  = 0.0f;

    // Shadow maps are reversed-Z too, on the same format and clear.
    inline constexpr VkFormat kShadowFormat = VK_FORMAT_D32_SFLOAT;
}
