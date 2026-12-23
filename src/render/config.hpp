#pragma once

// Every renderer capacity and tuning knob, in one place so they can be edited
// and rebuilt while testing. Shaders read the counts they need from the Frame
// buffer at runtime, so nothing here is duplicated on the Slang side.

namespace encke::config
{
    // -- clusters ---------------------------------------------------------------
    // 16x9 tiles match a 16:9 screen. Logarithmic slices between the near and
    // far distances spend depth resolution close to the camera, where local
    // lights are. Past kClusterFar everything shares the last slice.
    inline constexpr u32 kClustersX           = 16;
    inline constexpr u32 kClustersY           = 9;
    inline constexpr u32 kClustersZ           = 24;
    inline constexpr u32 kClusterCount        = kClustersX * kClustersY * kClustersZ;
    inline constexpr u32 kMaxLightsPerCluster = 64;
    inline constexpr f32 kClusterNear         = 0.1f;
    inline constexpr f32 kClusterFar          = 400.0f;

    // -- scene capacity -----------------------------------------------------------
    // Per-frame upload buffers are sized from these; anything past them is
    // dropped from the frame, not an error.
    inline constexpr u32 kMaxObjects = 4096;
    inline constexpr u32 kMaxLights  = 1024;

    // Debug lines a frame draws, 32 bytes each in a host-mapped buffer per
    // frame in flight. A few dozen LOD 1 collision chunks, triangle by
    // triangle, take a few hundred thousand.
    inline constexpr u32 kMaxDebugLines = 1u << 19;

    // -- the sensor view ------------------------------------------------------------
    // What a view screen shows (render/components.hpp ViewScreen): the
    // scene's sensor camera through the whole pipeline a second time, into
    // targets of this size, then tonemapped by its own exposure into a
    // display image the screen samples. Fixed, so nothing is rebuilt as
    // screens come and go; the projection is widened to the screen in
    // whichever direction its shape does not fill. A view dome 120 by 60
    // degrees needs about 1.85 to 1 through a flat projection.
    inline constexpr u32 kSensorWidth  = 1920;
    inline constexpr u32 kSensorHeight = 1024;

    // Drawn only while its screen is in view and its bounds within this
    // many metres of the camera: from the bridge, not from the field.
    inline constexpr f64 kSensorRange = 12.0;

    // A view screen's white, cd/m^2: a bright display, near the ship's other
    // screens, which are exported at 2.7 times the ship's 500.
    inline constexpr f32 kViewScreenLuminance = 1000.0f;

    // -- indoors --------------------------------------------------------------------
    // The light of a cabin (render/components.hpp Indoors), from every
    // side alike, cd/m^2: a stand-in for its panels, which glow at 3000 and
    // light nothing, until there are lamps aboard. A little warm of white.
    // Brighter than a room is, so it can be read beside a view dome full of
    // sunlit Earth, or at a daylight exposure.
    inline constexpr array<f32, 3> kCabinAmbient{{1000.0f, 950.0f, 875.0f}};

    // -- the pilot's seat ---------------------------------------------------------------
    // The white of the ship's displays (ui/instruments), cd/m^2.
    inline constexpr f32 kInstrumentLuminance = 1500.0f;

    // Zoomed in: the vertical field of view, radians, and how long it takes
    // to get there, seconds. 30 degrees makes things some 2.6 times larger.
    inline constexpr f64 kSeatZoomFov     = 30.0 * 3.14159265358979323846 / 180.0;
    inline constexpr f64 kSeatZoomSeconds = 0.15;

    // Slower than this, m/s, a flown ship's view screens mark no heading.
    inline constexpr f64 kHeadingMinSpeed = 0.05;

    // -- terrain -------------------------------------------------------------------
    // An implicit octree per body (terrain/planet). LOD n's voxels are
    // 0.25 m * 2^n and its chunks 32 voxels on an edge; the finest LOD is the
    // one under the camera.
    inline constexpr u32 kTerrainFinestLod = 0;

    // A node splits while the camera is within this many of its edges of it,
    // so a leaf's voxel covers about the same angle wherever it is: about
    // 1 / (32 * this) radians.
    inline constexpr f64 kTerrainSplitFactor = 2.0;

    // A chunk is culled when |SDF| at its centre exceeds this many
    // half-diagonals, plus what the octaves its LOD leaves out could add. The
    // field's gradient is 1 plus the terrain's slope, so 1 is not safe, and
    // the example planet's mountain belts are steeper than 1.5 allows over a
    // chunk from LOD 4 to 8; planet_test measures them against this.
    inline constexpr f64 kTerrainCullFactor = 2.0;

    // Each body's surface map (terrain/surface_map): a cube of this many
    // texels a face side, about 12 km at the Earth's face centres, inside a
    // border of this many, which keeps filtering and the first four mips
    // from reaching into the next face's tile.
    inline constexpr u32 kSurfaceMapFace   = 1024;
    inline constexpr u32 kSurfaceMapBorder = 16;

    // Chunks from this LOD up, whose 16 km voxels are wider than most of the map's
    // texels, are shaded from the map instead of their vertices' materials,
    // which is also what the impostor draws: the handover then changes only
    // geometry, and that is under a pixel.
    inline constexpr u32 kSurfaceMapLod = 16;

    // The impostor takes over this much further out than the distance past
    // which no root node would split, and hands back at that distance.
    inline constexpr f64 kImpostorHysteresis = 1.25;

    // -- physics ----------------------------------------------------------------------
    // Steps a second, fixed whatever the frame rate.
    inline constexpr f64 kPhysicsHz = 60.0;

    // Most steps one frame may take to catch up with the wall clock; past it
    // the simulation falls behind rather than spiralling.
    inline constexpr u32 kPhysicsMaxSteps = 4;

    // The terrain LOD bodies collide with: 0.5 m voxels, 16 m chunks. The
    // ground drawn around the camera is LOD 0, whose octaves under 1 m this
    // leaves out, so a resting body can sink or hover by the centimetres they
    // add. LOD 2 left out those under 2 m and visibly buried crates' edges.
    inline constexpr u32 kCollisionLod = 1;

    // The ground around a moving body is built this far past its bound, so
    // it is there before the body reaches it. Every body keeps what lies
    // within twice this.
    inline constexpr f64 kCollisionMargin = 8.0;

    // A collision chunk no body has kept for this many steps is freed.
    inline constexpr u64 kCollisionKeepSteps = 300;

    // A body enters a ship's space once its sphere reaches into the ship's
    // volume, and leaves once it is clear of it by this much, so one in the
    // doorway does not go back and forth.
    inline constexpr f64 kShipSpaceHysteresis = 0.3;

    // Bodies in a ship's space, at most.
    inline constexpr u32 kShipMaxBodies = 4'096;

    // -- the walking character ---------------------------------------------------------
    // A capsule standing on its feet: full height and radius, metres, and the
    // eye below its top.
    inline constexpr f64 kCharacterHeight = 1.8;
    inline constexpr f64 kCharacterRadius = 0.3;
    inline constexpr f64 kEyeHeight       = 1.7;

    // Metres a second along the ground; Shift sprints.
    inline constexpr f64 kWalkSpeed   = 4.5;
    inline constexpr f64 kSprintSpeed = 9.0;

    // Straight up off the ground, m/s: about 1.2 m high under 9.81.
    inline constexpr f64 kJumpSpeed = 4.9;

    // How fast the velocity along the ground meets what is asked, per
    // second: quick on the ground, slow in the air, which keeps most of what
    // the jump took off with.
    inline constexpr f64 kGroundResponse = 12.0;
    inline constexpr f64 kAirResponse    = 1.0;

    // Standing and asked nothing, slower than this along the ground, m/s, it
    // stops dead. The easing alone only halves its speed every few steps, so
    // it would creep for ever by ever less.
    inline constexpr f64 kStopSpeed = 1.0e-3;

    // Steepest ground it walks up, and the steps it climbs and snaps down.
    inline constexpr f64 kMaxSlopeDegrees = 50.0;
    inline constexpr f64 kStepUp          = 0.4;
    inline constexpr f64 kStepDown        = 0.5;

    // Kilograms, for what it pushes and what pushes it.
    inline constexpr f64 kCharacterMass = 80.0;

    // -- flying a ship ---------------------------------------------------------------------
    // The torchship's, as accelerations at its wet 270 t (physics/ship_flight).
    // The main drive with the lever full ahead: 3 g, 7.9 MN.
    inline constexpr f64 kDriveAcceleration = 3.0 * 9.80665;

    // The same while boosted: 6 g. Free until something keeps count of heat
    // and propellant.
    inline constexpr f64 kBoostAcceleration = 6.0 * 9.80665;

    // The RCS along any axis, astern included: a 32 kN station at each end.
    inline constexpr f64 kRcsAcceleration = 2.0 * 32'000.0 / 270'000.0;

    // The RCS about any axis: half a turn from rest to rest in 20 s, speeding
    // up all the first half and slowing all the second, 4 pi / t^2.
    inline constexpr f64 kTurnAcceleration = 4.0 * 3.14159265358979323846 / (20.0 * 20.0);

    // What the stick hard over asks for under flight assist: the rate that
    // half turn peaks at, 18 degrees a second.
    inline constexpr f64 kTurnRate = kTurnAcceleration * 10.0;

    // The fastest a flown ship may go, m/s; Jolt clamps a body at 500 by
    // default. Jolt keeps velocity in f32, whose steps at this speed are
    // 8 mm/s.
    inline constexpr f64 kShipMaxSpeed = 100'000.0;

    // -- material textures ---------------------------------------------------------
    // Capped further by the device's maxSamplerAnisotropy.
    inline constexpr f32 kMaxAnisotropy = 16.0f;

    // -- geometry pool ----------------------------------------------------------------
    // Every mesh shares one vertex buffer and one index buffer of these many
    // elements: 288 MiB and 96 MiB of device memory. Nearly all of it is
    // terrain chunks, with room for the old and new chunks of a swap.
    inline constexpr u32 kGeometryVertexCapacity = 6u << 20;
    inline constexpr u32 kGeometryIndexCapacity  = 24u << 20;

    // -- uploads ----------------------------------------------------------------------
    // Staging memory each frame may copy to the GPU, per frame in flight, so
    // twice this in host memory. It is the per-frame upload budget: what does
    // not fit waits for a later frame. Materials stage map by map, so the
    // floor is one map: 80 MiB takes a 4K RGBA8 map (64 MiB) with room over.
    // A single texture or mesh bigger than this can never be streamed.
    inline constexpr u64 kStagingBytesPerFrame = 80ull << 20;

    // -- sun: cascaded shadow maps ------------------------------------------------
    // Splits blend logarithmic and uniform by kCascadeSplitLambda (1 is fully
    // logarithmic). Past kShadowDistance the sun is unshadowed; the last
    // kShadowFadeFraction of that range fades out so the edge does not show.
    inline constexpr u32 kCascadeCount       = 4;
    inline constexpr u32 kCascadeResolution  = 2048;
    inline constexpr f32 kShadowDistance     = 150.0f;
    inline constexpr f32 kCascadeSplitLambda = 0.75f;
    inline constexpr f32 kShadowFadeFraction = 0.1f;

    // How far past a cascade's bounding sphere, toward the sun, casters are
    // still rendered at their true depth. Anything nearer than that is clamped
    // to the near plane by depth clamp, which keeps it casting.
    inline constexpr f64 kCascadeCasterMargin = 200.0;

    // -- local shadows: spot lights -------------------------------------------------
    // At most this many shadow-casting spots are shadowed per frame, chosen
    // nearest the camera first among those in view and within their own
    // shadow range. The rest still light, unshadowed.
    inline constexpr u32 kMaxShadowedSpots     = 4;
    inline constexpr u32 kSpotShadowResolution = 1024;
    inline constexpr f64 kSpotShadowNear       = 0.05;

    // -- shadow bias ------------------------------------------------------------------
    // Rasterisation bias is negative because depth is reversed: pushing an
    // occluder away from the light makes its depth smaller. The normal offset
    // is in shadow-map texels, applied to the receiver along its normal.
    inline constexpr f32 kShadowBiasConstant = -2.0f;
    inline constexpr f32 kShadowBiasSlope    = -2.5f;
    inline constexpr f32 kShadowNormalOffset = 1.5f;

    inline constexpr u32 kShadowViewCount = kCascadeCount + kMaxShadowedSpots;

    // -- atmosphere -------------------------------------------------------------------
    // Hillaire's LUT sizes: transmittance by zenith (u) and altitude (v), and
    // multiple scattering by sun zenith and altitude, square.
    inline constexpr u32 kTransmittanceLutWidth  = 256;
    inline constexpr u32 kTransmittanceLutHeight = 64;
    inline constexpr u32 kMultiscatterLutSize    = 32;

    // The sky as seen from the camera, rebuilt every frame while it is inside
    // the atmosphere: azimuth from the sun (u) by zenith angle (v), the
    // horizon given most of the rows.
    inline constexpr u32 kSkyViewLutWidth  = 192;
    inline constexpr u32 kSkyViewLutHeight = 108;

    // The sun's angular radius as seen from the Earth, for its disk in the
    // sky: 0.2666 degrees.
    inline constexpr f64 kSunAngularRadius = 0.004653;

    // -- temporal antialiasing ---------------------------------------------------------
    // The jitter cycles through this many Halton (2, 3) points, and a capture
    // waits this many frames after discarding the history, one whole cycle,
    // so it is the same image whatever ran before.
    inline constexpr u32 kTaaJitterCount = 16;

    // Contrast Adaptive Sharpening in tonemap, 0 to 1, to give back what the
    // history blend softens. Only with TAA on.
    inline constexpr f32 kCasSharpness = 0.5f;

    // -- auto-exposure ----------------------------------------------------------------
    // Off: the scene's fixed Scene::ev100 is used instead.
    inline constexpr bool kAutoExposure = true;

    // The luminance histogram covers log2 luminance from kExposureLogMin over
    // kExposureLogRange stops. Anything darker -- empty sky, whose clear
    // colour is far below it -- lands in bin 0 and is ignored, so staring
    // into space does not drag the exposure up without limit.
    inline constexpr u32 kExposureBins     = 256;
    inline constexpr f32 kExposureLogMin   = -8.0f;
    inline constexpr f32 kExposureLogRange = 30.0f;

    // The average skips the darkest and brightest pixels, as fractions of the
    // counted ones, so a lamp or a pool of shade does not swing it.
    inline constexpr f32 kExposureLowPercentile  = 0.10f;
    inline constexpr f32 kExposureHighPercentile = 0.95f;

    // Limits on the EV100 the camera will adapt to, and a bias applied after
    // metering: positive brightens the image.
    inline constexpr f32 kExposureMinEv        = -2.0f;
    inline constexpr f32 kExposureMaxEv        = 18.0f;
    inline constexpr f32 kExposureCompensation = 0.0f;

    // Adaptation rate, per second, toward the metered EV. Like an eye,
    // faster when the scene gets brighter than when it gets darker.
    inline constexpr f32 kExposureSpeedBrighter = 3.0f;
    inline constexpr f32 kExposureSpeedDarker   = 1.0f;
}
