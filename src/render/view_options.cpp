#include "core/pch.hpp"

#include "render/view_options.hpp"

namespace encke
{
    char const* debug_view_name(DebugView view)
    {
        switch (view)
        {
        case DebugView::Lit:        return "lit (clustered)";
        case DebugView::BruteForce: return "lit (brute force)";
        }
        return "unknown";
    }

    char const* debug_window_title(DebugWindow window)
    {
        switch (window)
        {
        case DebugWindow::ClusterHeat: return "Lights per cluster";
        case DebugWindow::Normals:     return "Normals";
        case DebugWindow::Motion:      return "Motion vectors";
        case DebugWindow::Cascades:    return "Shadow cascades";
        }
        return "unknown";
    }

    char const* tonemap_name(Tonemap tonemap)
    {
        switch (tonemap)
        {
        case Tonemap::Aces:       return "ACES (Narkowicz fit)";
        case Tonemap::AgX:        return "AgX";
        case Tonemap::PbrNeutral: return "PBR Neutral";
        }
        return "unknown";
    }

    char const* wireframe_name(Wireframe wireframe)
    {
        switch (wireframe)
        {
        case Wireframe::Off:     return "off";
        case Wireframe::Overlay: return "over the image";
        case Wireframe::Only:    return "alone";
        }
        return "unknown";
    }
}
