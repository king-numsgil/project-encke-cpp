#pragma once

#include "assets/asset_manager.hpp"
#include "render/config.hpp"
#include "render/debug_lines.hpp"
#include "render/extract.hpp"
#include "render/geometry_pool.hpp"
#include "render/gpu_types.hpp"
#include "render/material.hpp"
#include "render/mesh.hpp"
#include "render/pipeline.hpp"
#include "render/shadows.hpp"
#include "vulkan/bindless.hpp"
#include "vulkan/buffer.hpp"
#include "vulkan/image.hpp"
#include "vulkan/staging.hpp"
#include "vulkan/texture.hpp"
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
    class Renderer
    {
    public:
        static constexpr u32 kFramesInFlight = 2;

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
        bool streaming_idle() const { return decoded_.empty() && geometry_.idle(); }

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
        // (render/instrument_atlas), of kInstrumentFormat, before the views
        // that show it; null for none, and displays draw their own material.
        // Read by draw(), so it must outlive it.
        static constexpr VkFormat kInstrumentFormat = VK_FORMAT_R8G8B8A8_SRGB;
        void set_instruments(Overlay* instruments) { instruments_ = instruments; }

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
            Buffer shadow_matrices;
            Buffer terrain;      // gpu::TerrainMaterial, kTerrainMaterialCount
            Buffer debug_lines;  // gpu::DebugVertex, two per line, kMaxDebugLines

            // VkDrawIndexedIndirectCommand: shadow view v's casters at
            // v * kMaxObjects.
            Buffer shadow_draws;

            u32 shadow_matrices_handle = BindlessSet::kInvalid;
            u32 terrain_handle         = BindlessSet::kInvalid;
            u32 debug_lines_handle     = BindlessSet::kInvalid;
        };

        // A view's own per-frame buffers, one set per frame in flight: all
        // of them in its view space.
        struct ViewBuffers
        {
            Buffer frame;
            Buffer objects;
            Buffer lights;
            Buffer shadow_views;
            Buffer atmosphere;   // gpu::Atmosphere

            // VkDrawIndexedIndirectCommand: the G-buffer's, then impostors.
            Buffer draws;

            u32 frame_handle        = BindlessSet::kInvalid;
            u32 objects_handle      = BindlessSet::kInvalid;
            u32 lights_handle       = BindlessSet::kInvalid;
            u32 shadow_views_handle = BindlessSet::kInvalid;
            u32 atmosphere_handle   = BindlessSet::kInvalid;
        };

        // One camera's frame through the pipeline, G-buffer to exposure:
        // its targets, its buffers, and what it keeps from frame to frame.
        // The main view is the swapchain's size and goes on to tonemap into
        // it; the sensor view is config::kSensorWidth by kSensorHeight and
        // tonemaps into the display image view screens sample. Shadow maps,
        // the atmosphere's LUTs, the cluster lists and the exposure histogram
        // are shared, used by one view after the other.
        struct View
        {
            char const* name = "main";
            VkExtent2D  extent{0, 0};

            Image albedo;
            Image normal;
            Image material;
            Image motion;
            Image depth;
            Image hdr;

            u32 albedo_handle      = BindlessSet::kInvalid;
            u32 normal_handle      = BindlessSet::kInvalid;
            u32 material_handle    = BindlessSet::kInvalid;
            u32 motion_handle      = BindlessSet::kInvalid;
            u32 depth_handle       = BindlessSet::kInvalid;
            u32 hdr_storage_handle = BindlessSet::kInvalid;
            u32 hdr_sampled_handle = BindlessSet::kInvalid;

            array<ViewBuffers, kFramesInFlight> buffers;

            // Last drawn frame's world transforms, for motion vectors: each
            // object's by entity, and the camera's view and projection. A
            // new entity has none and moves nowhere on its first frame.
            // Rebuilt each frame from the objects drawn (current_models is
            // the one being filled), so destroyed entities drop out.
            entt::storage<f64mat4> previous_models;
            entt::storage<f64mat4> current_models;
            optional<f64mat4>      previous_view;
            f64mat4                previous_projection{1.0};

            // TAA (shaders/taa.slang). Two history images, taken in turn:
            // each frame resolves into one while reading the other, then
            // exposure and tonemap read the one just written in HDR's
            // place. The one read was left READ_ONLY_OPTIMAL by the frame
            // that wrote it. `jitter_index` counts frames since the history
            // was last discarded, so the jitter sequence restarts with it.
            array<Image, 2> history;
            array<u32, 2>   history_storage_handles{{BindlessSet::kInvalid, BindlessSet::kInvalid}};
            array<u32, 2>   history_sampled_handles{{BindlessSet::kInvalid, BindlessSet::kInvalid}};
            u32             history_write = 0;
            bool            history_valid = false;
            u32             jitter_index  = 0;

            // Auto-exposure's state: a 1x1 EV100 that persists across
            // frames, registered twice like HDR, because compute writes it
            // in GENERAL and tonemap samples it in READ_ONLY_OPTIMAL.
            Image exposure_image;
            u32   exposure_storage_handle = BindlessSet::kInvalid;
            u32   exposure_sampled_handle = BindlessSet::kInvalid;
            bool  exposure_written        = false;   // image holds a value, in READ_ONLY_OPTIMAL

            // How many indirect draws upload_view() wrote; read by record().
            u32  gbuffer_draws  = 0;
            u32  impostor_draws = 0;
            bool sky_view_drawn = false;   // the camera is in the air
        };

        bool create_view(View& view, VkExtent2D extent);
        bool resize_view(View& view, VkExtent2D extent);
        void shutdown_view(View& view);

        // What every pass of `view` reads, for this frame's slot.
        gpu::Push view_push(View const& view, Scene const& scene) const;

        // What the main view's frame needs to draw the view screens: a
        // direction in the sensor's frame to its clip space, and the ship's
        // heading there for the symbols (gpu::Frame::screen_velocity). Each
        // screen's own angles go with its object.
        struct ScreenUpload
        {
            f64mat4 projection{1.0};
            f32vec4 velocity{0.0f};
        };

        // Writes `view`'s buffers for this frame from render_list_ as
        // `camera` sees it: frame, objects in view, lights, shadow lookups,
        // the air. `screen` is the sensor every view screen shows, or null
        // when it was not drawn.
        void upload_view(View& view, CameraView const& camera, Scene const& scene, AssetManager const& assets,
                         ScreenUpload const* screen);

        // Records `view` from the G-buffer to exposure, after the shadow
        // maps and LUTs, and returns its push with HDR and exposure where
        // tonemap reads them. `timed` marks each pass's section.
        gpu::Push record_view(VkCommandBuffer command, View& view, Scene const& scene, bool timed);

        // After record_view: what tonemap samples -> READ_ONLY_OPTIMAL.
        void handoff(VkCommandBuffer command, View& view);

        // The full-screen tonemap of `view` into `target`, a colour
        // attachment of the swapchain's format and the view's size.
        void record_tonemap(VkCommandBuffer command, View const& view, gpu::Push push, VkImageView target);

        // The main view's frame after record_view: debug views, tonemap,
        // debug draw, overlay, capture, present.
        bool finish_main(VkCommandBuffer command, VulkanSwapchain const& swapchain, u32 image_index,
                         Overlay* overlay, gpu::Push push);

        // A texture asset on the GPU, streamed in once and read-only after,
        // so unlike the targets it needs no per-frame barriers. Materials
        // are the AssetManager's and have no GPU state: each frame reads
        // which textures a material names and whether they have landed.
        struct GpuTexture
        {
            u32     generation = 0;   // of the handle it was made for
            Texture texture;
            u32     sampled = BindlessSet::kInvalid;
        };

        bool create_targets(VkExtent2D extent);
        void register_targets(bool first_time);
        bool create_sensor(VkFormat display_format);
        bool create_shadow_maps();
        bool create_material_resources();

        // Takes what `assets` has made Ready: meshes into the geometry pool,
        // textures onto the streaming queue. After the slot's fence and the
        // acquire, before the pool stages.
        void take_assets(AssetManager& assets);

        // Within this frame's staging budget, creates the queued textures
        // and stages their texels. Before upload(), which then sees them;
        // the copies go into this frame's command buffer.
        void stream_textures(AssetManager const& assets);

        // The pool range of a mesh handle, or null if the handle is stale or
        // its mesh has not been taken. Not necessarily resident yet.
        GeometryPool::Range const* mesh_range(MeshHandle handle) const;

        // The bindless handles a material samples, as gpu::Object::textures,
        // once every texture it names has landed or failed; nullopt before.
        optional<u32vec4> material_textures(MaterialAsset const& material,
                                            AssetManager const& assets) const;

        // Records the copies stream_materials() staged. First in the frame,
        // outside any rendering scope.
        void record_uploads(VkCommandBuffer command);

        // Extracts the scene into render_list_ and writes the frame's buffers
        // from it. Also plans this frame's shadows, which record() then draws.
        void upload(Scene const& scene, AssetManager const& assets, VkExtent2D extent,
                    FrameResources& resources);
        bool record(VkCommandBuffer command, VulkanSwapchain const& swapchain, u32 image_index,
                    Scene const& scene, Overlay* overlay);
        void destroy_image_semaphores();

        VulkanAllocator const* allocator_ = nullptr;
        VulkanDevice const*    device_    = nullptr;

        BindlessSet bindless_;

        View main_;

        // The view screens' camera (Scene::sensor), one render for every
        // screen, drawn in frames where any screen is in view and near
        // (config::kSensorRange), before the main view, whose G-buffer then
        // samples its display: tonemapped by its own exposure, in the
        // swapchain's format, which tonemap writes.
        // `sensor_drawn_` is this frame's, `sensor_was_drawn_` the last's: a
        // view that skipped frames has no history worth reprojecting.
        View  sensor_;
        Image sensor_display_;
        u32   sensor_display_handle_ = BindlessSet::kInvalid;

        // The ship's instruments, single-copy as the sensor's display is.
        bool     create_instruments();
        void     record_instruments(VkCommandBuffer command);
        Image    instrument_image_;
        u32      instrument_handle_ = BindlessSet::kInvalid;
        Overlay* instruments_       = nullptr;
        bool  sensor_drawn_          = false;
        bool  sensor_was_drawn_      = false;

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

        // Cascades first, then spots; fixed size, so not rebuilt on resize.
        // Single-copy like the G-buffer: each frame's entry barrier waits on
        // the previous frame's compute reads.
        array<Image, config::kShadowViewCount> shadow_maps_;
        array<u32, config::kShadowViewCount>   shadow_map_handles_{};
        VkSampler                              shadow_sampler_        = VK_NULL_HANDLE;
        u32                                    shadow_sampler_handle_ = BindlessSet::kInvalid;

        // What upload() took from the scene this frame; the renderer reads
        // nothing else of it.
        RenderList render_list_;

        // This frame's shadow views, and how many casters upload() wrote for
        // each. Planned from the main camera; the sensor view looks its
        // pixels up in the same maps. Read by record().
        ShadowPlan                           shadow_plan_;
        array<u32, config::kShadowViewCount> shadow_draws_{};

        // Scratch for upload_view(). The G-buffer's draws in view, each with
        // its nearest distance, sorted front to back before they are written,
        // so the depth test rejects hidden terrain before it is shaded; then
        // impostors, drawn last, behind everything, by impostor_pipeline_.
        vector<std::pair<f64, VkDrawIndexedIndirectCommand>> gbuffer_order_;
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

        // The atmosphere (shaders/atmosphere.slang). The LUTs depend on the
        // air alone, so they are rebuilt only when the atmosphere the camera
        // sees changes, and stay in READ_ONLY_OPTIMAL between; each is
        // registered twice, storage for its build, sampled for its readers.
        // The ambient buffer is written each frame by the ambient pass and
        // read by lighting, both compute.
        bool create_atmosphere_resources();

        Image     transmittance_lut_;
        Image     multiscatter_lut_;
        Image     sky_view_lut_;   // rebuilt by every view in the air
        u32       sky_view_storage_handle_ = BindlessSet::kInvalid;
        u32       sky_view_sampled_handle_ = BindlessSet::kInvalid;
        u32       transmittance_storage_handle_ = BindlessSet::kInvalid;
        u32       transmittance_sampled_handle_ = BindlessSet::kInvalid;
        u32       multiscatter_storage_handle_  = BindlessSet::kInvalid;
        u32       multiscatter_sampled_handle_  = BindlessSet::kInvalid;
        VkSampler lut_sampler_                  = VK_NULL_HANDLE;
        u32       lut_sampler_handle_           = BindlessSet::kInvalid;
        Buffer    atmosphere_ambient_;
        u32       atmosphere_ambient_handle_ = BindlessSet::kInvalid;

        bool taa_ = true;

        // What the LUTs were built for; nullopt until they first are.
        // `atmosphere_drawn_` is whether this frame has one; upload() sets
        // both flags and record() reads them.
        optional<AtmosphereView> lut_atmosphere_;
        bool                     atmosphere_drawn_ = false;
        bool                     rebuild_luts_     = false;
        bool                     luts_built_       = false;   // in READ_ONLY_OPTIMAL, else UNDEFINED

        // Neutral keeps the most colour and hue of the three; see CLAUDE.md.
        Tonemap tonemap_ = Tonemap::PbrNeutral;

        // Per-frame uploads. Textures taken from the asset manager wait in
        // decoded_ until the budget has room; pending_uploads_ are this
        // frame's staged copies.
        struct PendingUpload
        {
            Texture const* texture = nullptr;
            VkBuffer       buffer  = VK_NULL_HANDLE;
            VkDeviceSize   offset  = 0;
        };

        StagingArena                         staging_;
        vector<AssetManager::ReadyTexture>   decoded_;
        vector<PendingUpload>                pending_uploads_;

        // Host memory the swapchain image is copied into, created on the
        // first capture. `capture_` describes what the copy recorded.
        Buffer  capture_buffer_;
        bool    capture_requested_ = false;
        Capture capture_;
        bool    capture_recorded_  = false;

        GraphicsPipeline gbuffer_pipeline_;
        // The G-buffer's for impostors, which write their own depth, so kept
        // off the main pipeline, where it would cost every draw its early
        // depth test.
        GraphicsPipeline impostor_pipeline_;
        GraphicsPipeline shadow_pipeline_;
        GraphicsPipeline tonemap_pipeline_;
        GraphicsPipeline wire_pipeline_;
        GraphicsPipeline line_pipeline_;
        ComputePipeline  cluster_pipeline_;
        ComputePipeline  lighting_pipeline_;
        ComputePipeline  debug_pipeline_;
        ComputePipeline  histogram_pipeline_;
        ComputePipeline  adapt_pipeline_;
        ComputePipeline  transmittance_pipeline_;
        ComputePipeline  multiscatter_pipeline_;
        ComputePipeline  sky_ambient_pipeline_;
        ComputePipeline  sky_view_pipeline_;
        ComputePipeline  taa_pipeline_;
        ComputePipeline  atmosphere_pipeline_;

        // GPU state by asset handle index, checked against the handle's
        // generation. A mesh's pool id is not its handle index: the pool
        // reuses ids on its own terms. Texture is not movable, hence the
        // pointers; null until a texture has been uploaded.
        struct MeshSlot
        {
            u32 generation = 0;
            u32 pool       = 0;
            bool taken     = false;
        };

        GeometryPool                        geometry_;
        u32                                 terrain_vertices_handle_ = BindlessSet::kInvalid;
        vector<MeshSlot>                    meshes_;
        vector<u32>                         released_pool_ids_;   // handed back after stage()
        vector<std::unique_ptr<GpuTexture>> textures_;
        VkSampler                            material_sampler_        = VK_NULL_HANDLE;
        u32                                  material_sampler_handle_ = BindlessSet::kInvalid;

        // 1x1 white, standing in for a glTF material's missing albedo or
        // ORM map so its factors alone decide.
        Texture white_srgb_;
        Texture white_unorm_;
        u32     white_srgb_handle_  = BindlessSet::kInvalid;
        u32     white_unorm_handle_ = BindlessSet::kInvalid;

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
        // record() draws them and the wireframe.
        Wireframe         wireframe_       = Wireframe::Off;
        DebugLines const* debug_lines_     = nullptr;
        u32               debug_vertices_  = 0;
        bool              debug_overflowed_ = false;   // warned once
    };
}
