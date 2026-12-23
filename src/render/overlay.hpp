#pragma once

namespace encke
{
    // Whatever draws over the finished frame -- the UI. Two phases, because
    // uploads and barriers are illegal inside a rendering scope.
    class Overlay
    {
    public:
        virtual ~Overlay() = default;

        // Outside any rendering scope, before record(). `slot` is the
        // frame-in-flight index; its previous use has retired, so
        // anything the overlay keyed to that slot may be reused or freed.
        virtual void prepare(VkCommandBuffer command, u32 slot) = 0;

        // Inside the overlay rendering scope: one colour attachment, the
        // swapchain's ui_view() in ui_format(), contents loaded.
        virtual void record(VkCommandBuffer command) = 0;
    };
}
