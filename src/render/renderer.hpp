#pragma once

#include "render/asset_streamer.hpp"
#include "render/atmosphere_pass.hpp"
#include "config/render_sizes.hpp"
#include "render/debug_lines.hpp"
#include "render/extract.hpp"
#include "render/gpu_types.hpp"
#include "render/material.hpp"
#include "render/overlay.hpp"
#include "render/pipeline.hpp"
#include "render/render_view.hpp"
#include "render/shadow_pass.hpp"
#include "render/view_options.hpp"
#include "vulkan/bindless.hpp"
#include "vulkan/buffer.hpp"
#include "vulkan/image.hpp"
#include "vulkan/timestamps.hpp"

namespace encke
{
    class Scene;
    class VulkanAllocator;
    class VulkanDevice;
    class VulkanSwapchain;

    enum class FrameResult
    {
        Ok,
        // The swapchain no longer matches the surface. The caller must wait
        // for idle and recreate it; this frame produced nothing.
        OutOfDate,
        Error,
    };

    // Clustered deferred. Per frame:
    //
    //   1. shadows    raster  depth only: the sun's cascades, then the chosen
    //                         spot lights' maps
    //   2. G-buffer   raster  albedo, normal, material, motion, depth; emissive
    //                         seeds the HDR target
    //   3. clusters   compute assign lights to the froxel grid
    //   4. lighting   compute shade each pixel against its cluster's lights,
    //                         adding onto the HDR target
    //   5. exposure   compute luminance histogram, then meter and adapt EV100
    //   6. debug      compute one visualisation image per open debug window
    //   7. tonemap    raster  HDR -> swapchain, at the adapted exposure
    //   8. debug draw raster  wireframe and debug lines, depth-tested, when on
    //   9. overlay    raster  caller-recorded UI, through the swapchain's UI view
    //
    // One class in four files: renderer.cpp makes everything and paces the
    // frame, renderer_upload.cpp writes the frame's buffers from the scene,
    // renderer_record.cpp records the passes up to the HDR image, and
    // renderer_output.cpp what follows on the swapchain's. The parts that
    // stand alone are classes of their own: AssetStreamer, ShadowPass,
    // AtmospherePass, RenderView.
    class Renderer
    {
    public:
        static constexpr u32 kFramesInFlight = config::kFramesInFlight;

        Renderer() = default;
        ~Renderer();

        Renderer(Renderer const&)            = delete;
        Renderer& operator=(Renderer const&) = delete;
        Renderer(Renderer&&)                 = delete;
        Renderer& operator=(Renderer&&)      = delete;

        bool init(VulkanAllocator const& allocator, VulkanDevice const& device,
                  VulkanSwapchain const& swapchain);
        void shutdown();

        // Resizes every screen-sized target, rewrites their bindless slots in
        // place, and rebuilds per-image semaphores. Caller waits for idle.
        bool on_swapchain_changed(VulkanSwapchain const& swapchain);

        // Takes whatever `assets` has made Ready and streams it in within the
        // frame's staging budget, then draws `scene`. `overlay` may be null.
        FrameResult draw(VulkanSwapchain const& swapchain, Scene const& scene,
                         AssetManager& assets, Overlay* overlay);

        // The one global descriptor set. Mutable so the UI can register its
        // textures and samplers in it; every pipeline shares it.
        BindlessSet& bindless() { return bindless_; }

        void      set_debug_view(DebugView view) { debug_view_ = view; }
        DebugView debug_view() const { return debug_view_; }

        // Which visualisation images to draw this frame. Set it after the UI
        // has decided which windows are open and before draw(): a window
        // showing an image this frame did not draw would show stale content.
        void set_debug_window_open(DebugWindow window, bool open)
        {
            debug_open_[static_cast<u32>(window)] = open;
        }

        // Magnification for the motion visualisation. Motion is per-frame
        // displacement, so the right gain depends on the frame rate.
        void set_motion_gain(f32 gain) { motion_gain_ = gain; }

        // Wall-clock seconds since the previous frame, which auto-exposure
        // adapts over. `jump` skips adaptation and goes straight to the
        // metered value, so pinned-time captures come out identical.
        void set_frame_time(f64 seconds, bool jump)
        {
            frame_seconds_ = seconds;
            exposure_jump_ = jump;
        }

        // A finished frame, UI included, as the swapchain holds it: display
        // encoded, rows packed, four bytes per pixel in `format`'s order.
        struct Capture
        {
            vector<u8> pixels;
            u32        width  = 0;
            u32        height = 0;
            VkFormat   format = VK_FORMAT_UNDEFINED;
        };

        // Copies the next frame drawn into host memory. Ignored if the
        // swapchain cannot be copied from.
        void request_capture() { capture_requested_ = true; }

        // The copy request_capture() asked for, once the device is idle;
        // empty if none was recorded.
        optional<Capture> take_capture();

        // Everything taken from the asset manager has been uploaded. Until
        // then frames differ as assets land, so a capture waits for this and
        // for AssetManager::idle.
        bool streaming_idle() const { return streamer_.idle(); }

        void    set_tonemap(Tonemap tonemap) { tonemap_ = tonemap; }
        Tonemap tonemap() const { return tonemap_; }

        // Tonemap at this EV100 instead of the adapted one. Metering still
        // runs, so clearing it resumes from the metered value.
        void set_fixed_ev100(optional<f32> ev100) { fixed_ev100_ = ev100; }

        // Off draws every mesh at its own vertices, morph targets ignored: to
        // compare against, since off is what terrain looked like before.
        void set_geomorph(bool on) { geomorph_ = on; }
        bool geomorph() const { return geomorph_; }

        void      set_wireframe(Wireframe wireframe) { wireframe_ = wireframe; }
        Wireframe wireframe() const { return wireframe_; }

        // Lines to draw over the next frames, until changed; null or empty
        // draws none. Read by draw(), so they must outlive it. Past
        // config::kMaxDebugLines the rest are left out.
        void set_debug_lines(DebugLines const* lines) { debug_lines_ = lines; }

        // What draws the ship's instruments into their image
        // (render/instrument_atlas), of kAtlasFormat, before the views
        // that show it; null for none, and displays draw their own material.
        // Read by draw(), so it must outlive it.
        void set_instruments(Overlay* instruments) { instruments_ = instruments; }

        // The bindless handle of a texture asset, for them to draw, or
        // BindlessSet::kInvalid until it has landed.
        u32 sampled(TextureHandle handle) const { return streamer_.sampled(handle); }

        // Temporal antialiasing. Turning it on starts from an empty history.
        void set_taa(bool on)
        {
            main_.history_valid   = main_.history_valid && on;
            sensor_.history_valid = sensor_.history_valid && on;
            taa_                  = on;
        }
        bool taa() const { return taa_; }

        // Discards the history and restarts the jitter sequence, so the next
        // frames are the same whatever came before: for captures. The
        // sensor's too.
        void reset_taa()
        {
            main_.history_valid   = false;
            sensor_.history_valid = false;
        }

        // Whether the last frame drew the sensor view for a view screen.
        bool sensor_drawn() const { return sensor_drawn_; }

        // What terrain chunks blend; nullopt draws them with their own
        // Renderable's material alone.
        void set_terrain_palette(optional<TerrainPalette> const& palette) { terrain_palette_ = palette; }

        // Bindless sampled-image handle of a visualisation, in
        // READ_ONLY_OPTIMAL by the time the overlay runs. Stable across
        // resizes.
        u32 debug_window_image(DebugWindow window) const
        {
            return debug_sampled_handles_[static_cast<u32>(window)];
        }

        // Per-pass GPU time of the newest frame whose results are back, which
        // trails the frame being recorded by kFramesInFlight.
        span<GpuSection const> gpu_timings() const { return timestamps_.sections(); }

        // Time the last draw() spent blocked on the frame fence, image
        // acquisition and present, in milliseconds.
        f64 blocked_ms() const { return blocked_ms_; }

    private:
        // Shared by every view and rewritten by the CPU every frame, so one
        // set per frame in flight.
        struct FrameResources
        {
            Buffer terrain;      // gpu::TerrainMaterial, kTerrainMaterialCount
            Buffer debug_lines;  // gpu::DebugVertex, two per line, kMaxDebugLines

            u32 terrain_handle     = BindlessSet::kInvalid;
            u32 debug_lines_handle = BindlessSet::kInvalid;
        };

        // What the main view's frame needs to draw the view screens: a
        // direction in the sensor's frame to its clip space, and the ship's
        // heading there for the symbols (gpu::Frame::screen_velocity). Each
        // screen's own angles go with its object.
        struct ScreenUpload
        {
            f64mat4 projection{1.0};
            f32vec4 velocity{0.0f};
        };

        // -- renderer.cpp --
        bool create_targets(VkExtent2D extent);
        void register_targets(bool first_time);
        bool create_sensor(VkFormat display_format);
        bool create_instruments();
        bool create_frame_buffers();
        bool create_pipelines(VkFormat swapchain_format);
        bool create_commands();
        void destroy_image_semaphores();

        // -- renderer_upload.cpp --
        // Extracts the scene into render_list_ and writes the frame's buffers
        // from it. Also plans this frame's shadows, which record() then draws.
        void upload(Scene const& scene, AssetManager const& assets, VkExtent2D extent,
                    FrameResources& resources);
        void upload_terrain_palette(AssetManager const& assets, FrameResources& resources);
        void upload_debug_lines(f64mat4 const& view, FrameResources& resources);

        // The sensor, when a view screen is in view and near: its view's
        // buffers, and what the main view needs to show it.
        optional<ScreenUpload> upload_sensor(Scene const& scene, AssetManager const& assets, f64mat4 const& view,
                                             f64 aspect);

        // Writes `view`'s buffers for this frame from render_list_ as
        // `camera` sees it: frame, objects in view, lights, shadow lookups,
        // the air. `screen` is the sensor every view screen shows, or null
        // when it was not drawn.
        void upload_view(RenderView& view, CameraView const& camera, Scene const& scene, AssetManager const& assets,
                         ScreenUpload const* screen);

        // -- renderer_record.cpp --
        bool record(VkCommandBuffer command, VulkanSwapchain const& swapchain, u32 image_index,
                    Scene const& scene, Overlay* overlay);
        void record_instruments(VkCommandBuffer command);

        // What every pass of `view` reads, for this frame's slot.
        gpu::Push view_push(RenderView const& view, Scene const& scene) const;

        // Records `view` from the G-buffer to exposure, after the shadow
        // maps and LUTs, and returns its push with HDR and exposure where
        // tonemap reads them. `timed` marks each pass's section.
        gpu::Push record_view(VkCommandBuffer command, RenderView& view, Scene const& scene, bool timed);

        // What the engines blow out, added to the view's lit HDR, which stays in
        // GENERAL. Records nothing while none burns.
        void record_plumes(VkCommandBuffer command, RenderView const& view, gpu::Push const& push);

        // After record_view: what tonemap samples -> READ_ONLY_OPTIMAL.
        void handoff(VkCommandBuffer command, RenderView& view);

        // The full-screen tonemap of `view` into `target`, a colour
        // attachment of the swapchain's format and the view's size.
        void record_tonemap(VkCommandBuffer command, RenderView const& view, gpu::Push push, VkImageView target);

        // -- renderer_output.cpp --
        // The main view's frame after record_view: debug views, tonemap,
        // debug draw, overlay, capture, present.
        bool finish_main(VkCommandBuffer command, VulkanSwapchain const& swapchain, u32 image_index,
                         Overlay* overlay, gpu::Push push);

        VulkanAllocator const* allocator_ = nullptr;
        VulkanDevice const*    device_    = nullptr;

        BindlessSet bindless_;

        AssetStreamer  streamer_;
        ShadowPass     shadows_;
        AtmospherePass atmosphere_;

        RenderView main_;

        // The view screens' camera (Scene::sensor), one render for every
        // screen, drawn in frames where any screen is in view and near
        // (render.json's sensor.range), before the main view, whose G-buffer then
        // samples its display: tonemapped by its own exposure, in the
        // swapchain's format, which tonemap writes.
        // `sensor_drawn_` is this frame's, `sensor_was_drawn_` the last's: a
        // view that skipped frames has no history worth reprojecting.
        RenderView sensor_;
        Image      sensor_display_;
        u32        sensor_display_handle_ = BindlessSet::kInvalid;
        bool       sensor_drawn_          = false;
        bool       sensor_was_drawn_      = false;

        // The ship's instruments, single-copy as the sensor's display is.
        Image    instrument_image_;
        u32      instrument_handle_ = BindlessSet::kInvalid;
        Overlay* instruments_       = nullptr;

        // Scratch for upload(): every view screen this frame, which the
        // sensor is fitted to.
        vector<ViewScreen> sensor_screens_;

        // Written by compute in GENERAL, sampled by the UI in
        // READ_ONLY_OPTIMAL, so each is registered twice like HDR.
        array<Image, kDebugWindowCount> debug_images_;
        array<u32, kDebugWindowCount>   debug_storage_handles_{};
        array<u32, kDebugWindowCount>   debug_sampled_handles_{};
        array<bool, kDebugWindowCount>  debug_open_{};
        f32                             motion_gain_ = 5000.0f;

        // GPU-written by the cluster pass and read by lighting within the same
        // frame, so a single copy suffices given the barriers between them.
        Buffer cluster_counts_;
        Buffer cluster_lights_;
        u32    cluster_counts_handle_ = BindlessSet::kInvalid;
        u32    cluster_lights_handle_ = BindlessSet::kInvalid;

        array<FrameResources, kFramesInFlight> frames_;

        // What upload() took from the scene this frame; the renderer reads
        // nothing else of it.
        RenderList render_list_;

        // Scratch for upload_view(). The G-buffer's draws in view, each with
        // its nearest distance, sorted front to back before they are written,
        // so the depth test rejects hidden terrain before it is shaded; the same
        // for materials with holes, drawn after them by cutout_pipeline_; then
        // impostors, drawn last, behind everything, by impostor_pipeline_.
        vector<std::pair<f64, VkDrawIndexedIndirectCommand>> gbuffer_order_;
        vector<std::pair<f64, VkDrawIndexedIndirectCommand>> cutout_order_;
        vector<VkDrawIndexedIndirectCommand>                 impostor_order_;

        // Auto-exposure's histogram, GPU-only, shared by the views: each
        // view's adapt pass zeroes it after reading, so it starts each view
        // empty.
        Buffer exposure_histogram_;
        u32    exposure_histogram_handle_ = BindlessSet::kInvalid;
        f64    frame_seconds_           = 0.0;
        bool   exposure_jump_           = true;
        optional<f32> fixed_ev100_;
        bool          geomorph_ = true;

        optional<TerrainPalette> terrain_palette_;

        bool taa_ = true;

        // Neutral keeps the most colour and hue of the three; see CLAUDE.md.
        Tonemap tonemap_ = Tonemap::PbrNeutral;

        // Host memory the swapchain image is copied into, created on the
        // first capture. `capture_` describes what the copy recorded.
        Buffer  capture_buffer_;
        bool    capture_requested_ = false;
        Capture capture_;
        bool    capture_recorded_  = false;

        GraphicsPipeline gbuffer_pipeline_;
        // The G-buffer's for materials with holes, which discard: off the main
        // pipeline for the same reason as impostors. It culls nothing.
        GraphicsPipeline cutout_pipeline_;
        // The G-buffer's for impostors, which write their own depth, so kept
        // off the main pipeline, where it would cost every draw its early
        // depth test.
        GraphicsPipeline impostor_pipeline_;
        GraphicsPipeline tonemap_pipeline_;
        GraphicsPipeline wire_pipeline_;
        GraphicsPipeline line_pipeline_;
        GraphicsPipeline plume_pipeline_;
        ComputePipeline  cluster_pipeline_;
        ComputePipeline  lighting_pipeline_;
        ComputePipeline  debug_pipeline_;
        ComputePipeline  histogram_pipeline_;
        ComputePipeline  adapt_pipeline_;
        ComputePipeline  taa_pipeline_;

        VkCommandPool command_pool_ = VK_NULL_HANDLE;

        array<VkCommandBuffer, kFramesInFlight> commands_{};
        array<VkSemaphore, kFramesInFlight>     image_available_{};
        array<VkFence, kFramesInFlight>         in_flight_{};

        // One per swapchain image, not per frame in flight: a frame slot maps
        // to a different image over time, and reusing a pending signal is
        // invalid.
        vector<VkSemaphore> render_finished_;

        GpuTimestamps timestamps_;
        f64           blocked_ms_ = 0.0;

        u32       frame_      = 0;
        DebugView debug_view_ = DebugView::Lit;

        // Debug drawing. upload() writes the lines' ends and counts them;
        // finish_main() draws them and the wireframe.
        Wireframe         wireframe_       = Wireframe::Off;
        DebugLines const* debug_lines_     = nullptr;
        u32               debug_vertices_  = 0;
        bool              debug_overflowed_ = false;   // warned once
    };
}
