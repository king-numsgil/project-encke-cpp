#pragma once

// How a frame can be shown, as the renderer, the UI and scenario files all
// name it. Apart from render/renderer.hpp, so naming one of these does not
// take in the renderer.
namespace encke
{
    // How the frame itself is shaded. Values must match the debug_view check
    // in shaders/lighting.slang.
    enum class DebugView : u32
    {
        Lit        = 0,
        BruteForce = 1,   // every light, no clusters; must match Lit
    };

    // Visualisations drawn into their own images for UI windows, not over the
    // frame. debug_view in shaders/debug_views.slang is kFirstDebugWindowView
    // plus this value.
    enum class DebugWindow : u32
    {
        ClusterHeat = 0,
        Normals     = 1,
        Motion      = 2,
        Cascades    = 3,
    };

    // The display curve. Values must match the switch in shaders/tonemap.slang.
    enum class Tonemap : u32
    {
        Aces       = 0,   // Narkowicz's per-channel fit
        AgX        = 1,
        PbrNeutral = 2,   // Khronos PBR Neutral
    };

    inline constexpr u32 kTonemapCount = 3;

    // The scene's triangle edges, drawn after tonemap: over the image, or
    // alone on a dark ground. Hidden edges stay hidden either way, since
    // they are tested against the G-buffer's depth.
    enum class Wireframe : u32
    {
        Off     = 0,
        Overlay = 1,
        Only    = 2,
    };

    inline constexpr u32 kWireframeCount = 3;

    inline constexpr u32 kDebugWindowCount      = 4;
    inline constexpr u32 kFirstDebugWindowView  = 2;

    // What the UI and the log call them.
    char const* debug_view_name(DebugView view);
    char const* debug_window_title(DebugWindow window);
    char const* tonemap_name(Tonemap tonemap);
    char const* wireframe_name(Wireframe wireframe);
}
