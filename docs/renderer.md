# Renderer

Clustered deferred, with a forward pass for transparency to come. Decided
2026-09-20 against Forward+ and the visibility buffer. The previous three
Enckes were Forward+, and not building the same renderer a fourth time is a
legitimate reason; do not "correct" it back on efficiency grounds. The
hardware case holds too: Pascal has no hardware ray tracing, so screen-space
techniques carry GI and reflections and want a G-buffer, and its weak async
compute blunts one of Forward+'s advantages.

The visibility buffer was set aside, not ignored: its bandwidth win is
modest at 1080p with hand-authored geometry. Its lasting advantage, no fixed
G-buffer layout constraining materials, is the reason to revisit it if the
material system starts fighting the layout. It costs mandatory bindless,
analytic UV derivatives and per-material binning.

## The frame

Orchestrated by `Renderer`, then the UI. `renderer.cpp` makes and frees what
it owns and runs a frame; `renderer_upload.cpp` fills the frame's buffers from
the scene, `renderer_record.cpp` records the scene passes and
`renderer_output.cpp` what lands on the swapchain. Shadows
(`shadow_pass`), the atmosphere (`atmosphere_pass`) and asset uploads
(`asset_streamer`) are classes of their own.

| Pass | Kind | Does |
| --- | --- | --- |
| shadows | raster | depth only: the sun's cascades, the planet's map, the nearest ships', then each chosen spot's |
| sensor | all | when a view screen is near: the sensor's G-buffer to exposure, tonemapped into its display |
| G-buffer | raster | albedo/ao, octahedral normal, roughness/metallic, motion, depth; emissive seeds HDR |
| sky ambient | compute | with air: LUTs when it changed, the environment around the camera, the sky-view LUT |
| clusters | compute | one thread per froxel, every light against its view-space AABB |
| lighting | compute | view position from depth, shades against the froxel's lights, adds onto HDR |
| atmosphere | compute | with air: sky where nothing was drawn, aerial perspective over what was |
| plumes | raster | while an engine burns: what it blows out, added onto HDR |
| TAA | compute | resolves HDR into the history, which exposure and tonemap read |
| exposure | compute | luminance histogram, then one group meters and adapts EV100 |
| debug views | compute | one image per open debug window; skipped when none is open |
| tonemap | raster | full-screen triangle, exposure + curve, and the stars, into the sRGB swapchain |
| debug draw | raster | when on: wireframe and debug lines, depth-tested |
| overlay | raster | the UI, its own rendering scope on the UI view, `LOAD` |

Tuning values are in `assets/config/render.json`, read once at startup
(`config/render.hpp`); names like `sensor.range` below are its keys.
Capacities and image sizes are constants in `config/*_sizes.hpp`. Shaders
read counts from the Frame buffer, so none is duplicated in Slang but the
histogram's 256 bins.
16x9x24 froxels, logarithmic in depth between 10 cm and 400 m, 64 lights a
froxel: most slices land in the first tens of metres, where a ship interior
or a landing site has its lights.

## Geometry and draws

- Every mesh lives in one `GeometryPool`: one vertex and one index buffer,
  carved by VMA virtual blocks counting in elements, so a range's offset is
  directly a `vertexOffset` or `firstIndex`. Mesh ids are dense and reused
  after `release`, which frees ranges only when the releasing frame's slot
  comes round. Meshes upload through the staging arena and draw from the
  frame they are staged in. Beside it, a storage buffer of `TerrainVertex`
  indexed like the vertices. Terrain fills its part, and so do models with a
  second UV set (`second_uv_vertex`), whose part would otherwise lie unused:
  the set costs `Vertex`, the shadow passes and every other mesh nothing.
- Each raster pass is one indirect draw: `upload()` writes a
  `VkDrawIndexedIndirectCommand` per object, `record()` binds the pool once.
  The object index is `firstInstance`, read as **`SV_VulkanInstanceID`**;
  `SV_InstanceID` is lowered to `InstanceIndex - BaseInstance` and reads 0.
  Draw lists are built on the CPU, capped at `kMaxObjects` (4096).
- G-buffer draws are frustum-culled and sorted front to back on the CPU, by
  each object's bounding sphere in f64 (`sphere_in_view`), terrain spheres
  grown by a parent voxel for the morph.
- **Materials with holes** (`Cutout`, a glTF's `MASK`) have pipelines of their
  own in the G-buffer and shadow passes, drawn after the solid ones, since a
  shader that may discard costs its draws the early depth test. Those cull
  nothing, so these alone may be two-sided; one that is not discards its back
  faces. A back face is shaded as the front is and its normal turned round
  last, so a bump on one side is a dent on the other.
- The cutoff is the material's while the texture is not minified, and by two
  texels a pixel an interleaved gradient noise instead (`lib/cutout.slang`).
  Alpha averaged over a pixel is the share of it that is solid; one cutoff
  makes a distant grating all solid or all gone, and mipmaps kept to a
  constant coverage do too once a whole mesh of it fits a texel. The noise
  turns with TAA's jitter, whose blend averages it. What is left in one frame
  is a faint pattern, plain with TAA off.
- The G-buffer is lean: octahedral normals in RG16_UNORM, motion vectors
  RG16F storing `uv_previous - uv_current` through `ndc_to_uv`. Motion is
  per-frame displacement, so it scales with frame time; uncapped it sits
  near fp16's smallest normal, which is expected.

## Views and the sensor

A view is one camera through the pipeline from the G-buffer to exposure:
its targets, per-frame buffers (frame, objects, lights, shadow lookups,
air, draws) and what it keeps between frames (last frame's models and
view, TAA history and jitter, adapted EV100). `RenderView`. The main
view is the swapchain's size and goes on to the debug views, tonemap,
debug draw and the UI. Shadow maps, the LUTs, the cluster lists, the
ambient buffer, the sky-view LUT and the exposure histogram are shared and
used by one view after the other; the barriers that covered last frame's
reads cover the previous view's the same way.

The sensor view feeds view screens (`ViewScreen`, the bridge's domes), one
render for all of them. It is drawn only in a frame where some screen
object is resident, in the main frustum and within `sensor.range`;
otherwise every screen draws its own flat material. The frustum test sees
no walls, so it is also drawn from the decks below the bridge. It runs before the main view at a
fixed `kSensorWidth` by `kSensorHeight`, is culled against its own
projection, has its own TAA and auto-exposure, and is tonemapped into a
display image in the swapchain's format, which the main G-buffer samples.

- A screen is a display, not a window: a texel's angles (`DomeScreen`)
  are a direction in the sensor's frame, not the screen's. That is what
  lets screens turned any way share the render: the pilot's and the
  tactical dome, turned half round from it, show the same picture laid out
  the same way, starboard on the right of both. `sensor_camera` points the
  sensor at the middle of every screen's elevations, seen or not, so the
  picture does not change as screens come into view, and widens a flat
  projection over every screen's edges. The main frame carries direction
  -> sensor clip (`Frame::screen_projection`), unjittered.
- What is a screen's own goes in its object (`Object::screen`): its angles
  and its white, `sensor.luminance`. A per-screen HUD goes there too.
- The ship's interior and seats are `Indoors` (`ModelSpawn::indoors`), and
  a body is while it is in a ship's space. The G-buffer marks their pixels with
  alpha 0 in the light target, which had no other use, and the lighting pass
  gives them no sun and `cabin_ambient` for an environment. The hull stays
  outdoors. Without it the environment, which knows nothing of the hull,
  lit the cabin with the planet below.
- A screen only glows. As dark glass it reflected the environment, which
  knows nothing of the hull: over the sunlit Earth that tinted black space
  blue, a different blue with each attitude. It writes black, all metal and
  zero occlusion to the G-buffer, which the lighting pass takes as reflecting
  nothing and leaves alone.
- A flown ship's screens carry its flying symbols (`lib/hud`): a crosshair on
  the bow, prograde in green and retrograde in orange, the last two over
  `instruments.heading_min_speed`. They are drawn from each pixel's direction, so they
  are sharp whatever the sensor's resolution. The heading is
  `ShipFlight::velocity`, in the world, which the Earth stands still in.
- Shadows are planned from the main camera. The sensor's frame sets
  `shadow.w`, which picks a pixel's cascade by which map holds it rather
  than by view depth; outside every cascade it is unshadowed.
- A sensor that skipped frames drops its history and last frame's models.
- GPU timings put the whole sensor view in one "sensor" section.

## What glows by its heat

A part whose material the ship's file lists in `glows` carries a `Glow`: four temperatures
from the mods each frame, one for each quarter around the ship. `lib/glow.slang` turns
them into colour and strength in the G-buffer, through the material's emission map.

- The look is the Vera Rubin's file's (`VERA_RUBIN.md`, section 13): a blackbody's colour at
  0.85 of the temperature, and a strength with its eighth power. Styled, since the real
  thing would only look white.
- The skin is six meshes, five of them with an origin of their own, so mesh space does not
  tell the quarters apart. `Glow::across_x` and `across_z` take it to the model's x and z.
- A glow with a `marker` is in the model that goes at that node, and in that copy alone:
  the four candles are one file and glow apart. Its quarters are then that model's own.
- It lights nothing: the ground under a hot ship and her own legs do not see it.
- Only the player's own ship glows. How hot another's is would come over the bus.

## Plumes

What an engine blows out is a `Plume`, from the modules' files by way of the ship's plan,
with a `Light` beside it on the same entity. Each frame the mods say how strong it is, how
orange and how many pulses a second it has (`Scene::set_plumes`). `shaders/plume.slang` makes the
geometry from the vertex number, so there is no mesh: two cones and a glow at the nozzle.

- **A surface seen edge-on fades**, since the gas is thinnest there, so a cone has no outline.
  Seen from behind, every surface is edge-on, and the glow, which faces the camera, stands in
  for the gas looked along.
- It adds to HDR after the air and before TAA. HDR stays in `GENERAL` for it, as storage for the
  passes on either side. It writes no depth and no motion, and reads depth instead of testing
  against it, to fade out softly where it meets the hull.
- HDR is half floats, so what one surface adds is capped well under 65504. Infinity would get
  into TAA's history and stay there.
- Styled, as the glow of hot parts is: the torch is blue-white on bare pellets and goes to
  orange with the logarithm of its neon, since AUTO takes a small part of the most there is.
- The pulses run down it by the scene's clock, which a scenario pins, so captures have them
  standing still.
- The light shines every way and casts no shadow, so it reaches the tail and the legs through
  the bell. It lights nothing `Indoors`.
- Not drawn in a debug view.

`scenarios/exhaust.json` has the torch and the candles, and the bell glowing.

## Stars

Made up, by decision: a procedural sky and no catalogue. `lib/stars.slang` has a cube of cells
around the camera, each with one star or none, hashed from the cell's number. They are fixed to
the world's axes (`Frame::view_to_world`), so they are what a turn is seen against.

- **They are drawn in the tonemap pass, after the display curve**, in display values, so they
  are always there. Real ones would be far too faint beside a sunlit hull, and the exposure
  would drive them in and out. Only where nothing was drawn (depth 0), and they go out as the sky
  itself gets to a twentieth of white, by day or at the Earth's edge.
- They come after TAA, which would smear points this small, and are round dots a fraction of a
  pixel wide on the screen, whatever the field of view.
- The domes have them through the sensor's own tonemap.
- `stars` in `render.json` has how bright, how many and how large.

`scenarios/stars.json`.

## Frames in flight and uploads

- Two frames in flight. `image_available` semaphores and fences are per
  frame; `render_finished` semaphores are per swapchain image, since a frame
  index maps to different images over time and signalling a semaphore with
  a pending wait is invalid.
- MAILBOX where offered, FIFO otherwise. A CPU limiter holds 60 fps on top
  (`platform/frame_limiter`), sleeping with `SDL_DelayNS` to a deadline that
  advances by whole periods; MinGW's `sleep_for` lands on the 15.6 ms tick.
  Its sleep pumps events at up to 120 Hz (`FrameLimiter::idle_until`), sub-frame
  event stamping; `docs/input.md` has why.
- Startup buffers are device-local, filled through `submit_immediate`, which
  waits on the queue. Per-frame uploads go through `StagingArena` instead:
  one per frame in flight, rewound after the slot's fence. Its size,
  `kStagingBytesPerFrame` (80 MiB, a 4K RGBA8 map), is the upload budget.
  Staging happens after the acquire: a frame that returns OutOfDate reuses
  its slot and would rewind the arena over copies it never recorded.
- Every buffer the CPU writes is `HOST_COHERENT`, required, so nothing has to
  remember `vmaFlushAllocation`.
- The swapchain is rebuilt only when the size differs; a resize event fires
  once at startup for the initial size.

## Colour and the UI

- The swapchain is `B8G8R8A8_SRGB`: shaders write linear and the hardware
  encodes. The clear colour is linear. Author colours in sRGB and call
  `srgb_to_linear`.
- The UI prefers a UNORM view of the sRGB swapchain (mutable format,
  `VK_KHR_swapchain_mutable_format`, optional), since ImGui's styles were
  tuned for sRGB-space blending. `shaders/imgui.slang` decodes ImGui's sRGB
  vertex colours to linear and re-encodes when writing UNORM
  (`push.ui_encode_srgb`). Without the extension it blends in linear space;
  the `srgb_ui` scenario setting forces that path.
- `ui/imgui_vulkan` is a fork of ImGui `v1.93.0-docking`'s Vulkan backend,
  version-locked, with ImGui's MIT notice kept in both files. Upgrading means
  porting upstream's changes. It allocates through VMA, uses bindless
  textures (`ImTextureID` is a sampled-image handle plus one, since 0 is
  reserved; build it with `ImGuiVulkan::texture_id`), records uploads in
  `prepare()` with retire lists per slot, shares `gpu::Push`, and has no
  multi-viewport. A target shown with `ImGui::Image` must be in
  `READ_ONLY_OPTIMAL` through a barrier naming `FRAGMENT_SHADER`; the
  G-buffer barriers name compute only.
- The overlay is an interface (`render/overlay.hpp`) so the renderer never
  includes ImGui: `prepare(command, slot)` outside any scope, `record` inside.
  The ship's displays come through the same interface, drawn by a 2D renderer of our
  own, `ui/paint` (`docs/instruments.md`).

## Clustering

- `shaders/lib/cluster.slang` is the single source of cluster addressing. If
  build and lighting disagree on a point's froxel nothing errors; lighting
  goes missing at boundaries.
- View distance from depth is `distance_from_depth` there and nowhere else:
  the camera's near plane, read from the projection, over the depth sample.
  Dividing the cluster grid's near instead put every position at twice its
  distance, and brute force shared the mistake.
- Key 2, `DebugView::BruteForce`, shades every light without clusters; it
  and clustered must be byte-identical (`scenarios/debug_views.json`). It
  cannot catch what both share.
- Key 3's lights-per-cluster heat map must show variation, or every froxel
  holds every light.

## Debug views and drawing

- Keys 1 and 2 choose shading, 3 to 6 toggle a window each: lights per
  cluster, normals, motion, shadow cascades. `shaders/debug_views.slang`
  writes one RGBA16F image per open window, sampled by the UI. `App::draw_ui`
  says which are open after ImGui ran, since a window closed this frame must
  not be sampled from an image the frame did not draw. Digit keys are ignored
  only while ImGui has a text field active (`WantTextInput`);
  `WantCaptureKeyboard` is true whenever a window has focus and ate them.
- F4 cycles the wireframe, F5 shows collision shapes, F6 each drawn terrain
  chunk's box; scenarios set `wireframe`, `collision`, `octree`. One raster
  pass after tonemap, into the swapchain, so its colours are display sRGB;
  skipped when nothing is on. Depth-tested against the G-buffer's depth,
  bound read-only, never written. Unjittered: both vertex stages take
  `Frame::taa.xy` back out, and pull depth 0.4% toward the camera.
- The wireframe is the G-buffer's own draws in `VK_POLYGON_MODE_LINE`,
  morphed by the same `morph_vertex`; terrain coloured by LOD. Debug lines
  are f64 world-space segments (`DebugLines`) taken to view space in f64, at
  most `kMaxDebugLines`, past which the rest are dropped with one warning.
- GPU timings (`vulkan/timestamps`) are a chain of stamps at `ALL_COMMANDS`,
  so sections tile the frame and hide any overlap. Results trail by
  `kFramesInFlight`. The G-buffer section includes any wait on the acquire
  semaphore. Timings are a relative signal within a session, never figures
  worth recording.

## Shadows

The sun is directional with `kCascadeCount` cascades; local shadows are spot
lights, at most `kMaxShadowedSpots` a frame, one perspective map each. A
point light is a spot whose `cos_outer` is below -1. Spots over shadowed
point lights: one map instead of a cube of six.

- `render/shadows.cpp` plans in f64: the brightest `Star` at the camera gives
  the sun's direction and illuminance; each map's `world -> clip` is composed
  with every model matrix before narrowing.
- Cascades are bounding spheres of their frustum slice, snapped to whole
  texels in f64 world space against a fixed anchor, so turning does not
  resize the map and the grid does not slide. In space the anchor is the player's ship.
- The nearest `kMaxShadowedShips` ships each have a map of the sun's to
  themselves and are in no cascade: a cascade is fitted to the view, and most of
  them held all of a ship, drawn again for each. What the sun lights looks in the
  cascades and in every ship's map, and is lit if none shades it, so a ship and
  the ground shade each other with nothing to switch between space and landing.
  - The map is fitted in the ship's frame, so it neither changes size nor slides
    over her as she turns.
  - A point beyond the map's box, as the ground under her is, is in the shadow
    of anything in it, so her shadow falls at any distance, past the cascades'
    reach too. Its edge is as sharp there as on her hull, which is too sharp.
  - Seen from far off its taps spread to a pixel's width, or it would shimmer.
- A map nothing casts in is not drawn, and its strength is 0, for the shaders not
  to sample it. In space that is every cascade. A planet under a ship has to be
  told from one between her and the sun for that (`ShadowMapView::may_cast`),
  so a plain sphere's bounds are its radius and not its box's corners.
- Nor is one drawn that lies wholly in a planet's shadow
  (`AtmosphereView::shadows`, `ShadowMapView::sunless`), where the transmittance
  LUT leaves no sunlight to shadow. Only a planet with air counts, since the
  lighting pass knows of no other: one without has to be in the maps itself, and
  so shades only as far as they reach. `scenarios/night.json` has the Vera Rubin
  in the Earth's shadow and `sunset.json` at its edge.
- What is `Indoors` is in none of the sun's maps: the sun does not reach it, and
  the hull around it casts its shadow. On the Vera Rubin it is nearly half of the
  triangles. Spots draw it.
- `scenarios/ship_shadow.json` has a ship and the ground shading each other, and
  `ship_shadow_space.json` a ship herself.
- Maps are reversed-Z like everything else, so rasterisation bias is
  negative; the comparison sampler's border is depth 0, off the map reads
  lit. Depth clamp is on, so casters nearer the sun than the near plane still
  cast.
- The sampler binding is aliased as `SamplerState` and
  `SamplerComparisonState`; comparison belongs to the `VkSampler`, so this is
  legal, and slangc's warning 39001 is disabled.
- Holes are cut in the maps too. Bars about a texel wide or less, which in the
  sun's maps a grating's are, blur into an even partial shade. A lamp near a
  grating has texels fine enough there to cast its bars apart. Their noise
  stays the same from frame to frame, but is laid on the map's texels, so it
  slides over the shade when a cascade moves.
- **A spot must not sit in the plane of a face beside it**: that face is
  edge-on in the map, and depth clamp flattens it into an occluder cutting
  the pool in half. The mast lights hang 0.2 m toward their targets.

## Planetshine

Far over a planet, the light it sends back is a light of its own
(`Planetlight`, `world/bodies`), with a direction and a shadow. Near the ground
it is not one light but everything around, so there the ambient environment
stays. `planetshine` in `render.json` has the altitudes one fades into the other
between; `RenderList::ambient_share` is where the camera is in that. Above them
nothing lights what neither a star, a planet nor a lamp reaches, and it is black.

- It is a sphere, not a point: 400 km over the Earth it is 140 degrees wide, and
  a surface square to it still gets about a third of its light. `shade_planet`
  (`lib/pbr.slang`) has the exact diffuse for a sphere cut by the surface's
  horizon, which becomes a plain directional light as the planet shrinks.
- The body giving the most light at the camera is the one, by size in the sky,
  albedo and phase. Its radiance is the mean over its disc, so it is as bright on
  the side turned to its lit half as on the other. With an atmosphere,
  `ambient_main` takes that mean from the march that draws the planet, since most
  of the Earth's blue is its air; without, the CPU's sum over bare ground serves.
- Nothing `Indoors` gets it or casts its shadow. One orthographic map is fitted
  around the outdoor models near the camera, never the ground.
- The shadow is sixteen taps over a wide disc, turned per pixel for TAA to
  average. Each tap is a ray toward one part of the planet and counts by how
  squarely the surface faces it. So the outside of a flank, whose rays leave the
  hull, is lit, and the inside of the same wall, whose rays cross the hull, is
  not. A plain blur gives both the same.
- The true penumbra is several times as wide as the distance to what casts it.
  `shadow_blur` caps it, because light leaks that far in past the outline of a
  closed hull. Several maps over the planet's disc would do without the cap, and
  were left for if one shows its limits.

`scenarios/planetshine.json` has the Vera Rubin near level, and
`planetshine_tail_down.json` standing on her tail, where the Earth shines up
through the tail's doors.

## Atmosphere

Hillaire's EGSR 2020 model: Rayleigh and Mie scattering, Mie and ozone
absorption, single scattering marched and higher orders from a LUT.
`shaders/lib/atmosphere.slang` is the model, `shaders/atmosphere.slang` the
passes. The same march runs over whatever part of a ray is in the shell, from
the ground to orbit.

- An `Atmosphere` sits beside a `Body`; the extract takes the one whose top
  is nearest the camera. One a frame.
- Kilometres on the GPU. The camera's altitude comes from f64, and ray-sphere
  intersections from `squared_excess`: `|o|^2 - r^2` differenced in f32 from
  a centre millions of metres away is off by kilometres squared.
- The ground that shadows the air is `kGroundDepth` (10 km) inside the
  radius, since terrain rises and falls about the radius by kilometres.
- Transmittance and multiple-scattering LUTs are built when the atmosphere
  seen changes. Every frame: the ambient pass marches 64 directions for the
  environment's sky and ground radiance, and in the air, the sky-view LUT.
- Lighting takes the sun through the air per pixel from the transmittance
  LUT. The atmosphere pass runs after lighting, in place on HDR: the sky from
  the sky-view LUT inside the air or marched from outside, the sun's disk
  scaled to 60000 to fit RGBA16F, and aerial perspective over geometry in 4
  to 32 analytically integrated steps.
- Without an atmosphere the passes are skipped and the environment is the
  CPU's (`shade_environment` in `lib/pbr.slang`: sunlit ground below the
  horizon, sky above at `Body::sky_fill`).

## Exposure and tonemapping

`shaders/exposure.slang` bins every pixel's log2 luminance; bin 0 takes
everything below the range and every pixel where nothing was drawn, and is
ignored: metering the sky from 80 km burned the planet to white.
`adapt_main` averages between two percentiles, meters EV100 as
`log2(L) + 3`, and adapts over wall-clock time. Tonemap's exposure is
`1 / (1.2 * 2^EV100)`, like the CPU's fixed EV.

- The state is a 1x1 R32F image registered twice, storage and sampled, since
  a buffer lives in exactly one of the read-only and writable bindings.
- The first frame, and every frame with animation pinned, jumps to the
  metered value, and the average is summed serially, so captures match.
- PBR Neutral is the default curve; T cycles ACES and AgX. Every curve
  desaturates bright colour, and exposure decides how much climbs the
  shoulder; Neutral kept the most saturation over the helmet and holds hue,
  where ACES skews toward yellow.
- The push constants are at 124 of the guaranteed 128 bytes.

## TAA

Karis 2014 and Playdead's INSIDE talk, in `shaders/taa.slang`.

- The jitter is a Halton (2, 3) point in the projection's third column,
  cycling through `taa.jitter_count`. Only this frame's rasterising
  projection carries it; **`view_at` in `lib/cluster.slang` takes it back
  out**, so everything reconstructing a view position must go through it.
- Motion vectors are unjittered. The sky has none; it reprojects by the
  camera's rotation (`Frame::sky_reprojection`).
- The resolve takes motion from the nearest surface in 3x3, samples history
  Catmull-Rom in five taps, clips toward the neighbourhood mean within one
  standard deviation in YCoCg, blends a tenth, all on colour compressed as
  c / (1 + luma) after last frame's exposure, so glints leave no fireflies.
- Two history images ping-pong; the resolve patches `push.hdr_storage` and
  `hdr_sampled` so exposure and tonemap read the history in HDR's place.
- A frame with no history passes HDR through untouched.
- CAS (`lib/cas.slang`, AMD's, MIT notice kept) sharpens in the tonemap
  pass on display values, only with TAA on.

## Shaders and bindless

Slang, compiled to SPIR-V at build time by `encke_add_shader()`; the build
requires the Vulkan SDK. One `.slang` produces one `.spv` with every entry
point, names kept by `-fvk-use-entrypoint-name`, beside the executable in
`shaders/`. slangc writes a depfile, so editing a module rebuilds what
imports it.

- `-matrix-layout-column-major`, or Slang silently transposes every GLM
  matrix.
- Shared conventions live in `shaders/lib/`, imported as `lib.<name>`, never
  open-coded per shader: above all `lib/screen.slang`, the fragment, NDC and
  UV conversions and their Y rules, and `lib/colour.slang`.

One global descriptor set, bound once per bind point, indexed by handles in
push constants. `vulkan/bindless.hpp` and `shaders/lib/bindless.slang` must
agree; only validation checks.

| Binding | Holds |
| --- | --- |
| 0 | sampled images (`READ_ONLY_OPTIMAL`) |
| 1 | storage images (`GENERAL`) |
| 2 | read-only storage buffers |
| 3 | samplers |
| 4 | writable storage buffers, compute only |

- 2 and 4 are split so vertex and fragment stages only ever get the
  read-only view and `vertexPipelineStoresAndAtomics` stays off. A buffer is
  registered in one of them; HDR is registered twice, once per layout.
- Handles are stable across a resize: `update_*` rewrites slots in place,
  legal only because the caller waits for idle first.
- `BindlessSet::release_sampled_image` puts slots on a free list, for
  ImGui's atlas rebuilds.
- The Intel iGPU is rejected: format-less storage images need
  `shaderStorageImageReadWithoutFormat`.

## Known gaps

- The cluster pass is brute force, every light against every froxel; lists
  silently drop past 64 lights.
- G-buffer, HDR and shadow maps are single-copy, so each frame's entry
  barriers wait on the previous frame's reads.
- The acquire semaphore gates the G-buffer pass though only tonemap needs it.
- No cascade blending; caster culling is bounding spheres; a spot losing its
  slot switches its shadow off in one frame; spots are limited to about 120
  degrees of cone.
- Shadows do not soften with the distance to what casts them. A ship past the
  nearest `kMaxShadowedShips` goes back in the cascades, in one frame, and her
  shadow with her ends where they do.
- A planet with no air casts only through the maps, so a ship behind the Moon is
  lit past the cascades' reach. Planetlight is not stopped by another planet in
  the way: moonlight reaches a ship with the Earth between.
- No aerial-perspective volume; the sun's disk has no limb darkening; no
  clouds or night light; one ambient environment a frame, at the
  camera, with no horizon occlusion, so grooves at grazing angles reflect
  ground they could not see.
- That environment reaches through hulls: parked in the field, the Vera Rubin's
  closed hot bay glows with the sky and the ground (`docs/roadmap.md`, to do).
- One planet lights at a time, and it changes at once when another gives more.
  Its shadow stops short on what leans away from it: the upper half of a flank
  loses light it would get from near the horizon.
- Metering averages without weighting: a few lamp heads against empty sky
  set the exposure.
- No specular antialiasing beyond TAA; no reactive mask for transparency. So a plume's puffs,
  which have no motion vectors, smear a little.
- A plume does not fade into the air, which would squeeze it, or splash off the ground. Past
  `kMaxPlumes` the rest are not drawn, and only the player's own ship has any.
- Motion vectors ignore the terrain geomorph.
- One sensor a scene. While it is drawn the GPU does about twice the work.
- The sensor's flat projection spends far more pixels per degree at a
  dome's edges than its middle, which is about half as sharp per degree
  as the main view at 1080p.
- No cascades are fitted to the sensor; past what the main camera's
  cascades hold, only ships' shadows are in its view.
- No lamps on the ship's decks: its panels and screens glow but light nothing,
  and `cabin_ambient` stands in, flat. Lamps are to be placed in an editor. The
  hot bay has four, by hand, under `lights` in `ships/vera_rubin.json`: point
  lights, which have no shadows, so they shine through walls as far as their
  radius. `Light::reach` keeps a ship's lamp to what is `Indoors` or to what is
  not, so the bay's do not light the deck over it.
- What is `Indoors` is so seen from outside too, through an open door or
  with the hull culled, and the character is not drawn.
- One overlay for every view screen (`docs/instruments.md`), in the dome's
  angular UV space (2:1, square angular texels, as `SCREENS.md` suggests),
  added as emission over the sensor's view in the G-buffer shader. Crisp
  whatever the sensor's resolution, its own per screen, and clear of the
  sensor's exposure and TAA, its handle beside the angles in
  `Object::screen`'s record. Drawing into the sensor's display instead was
  rejected: as coarse and uneven as the sensor's pixels, curved lines of
  constant elevation, and one HUD for every screen sharing the render.
