# Scene, assets and models

## The registry and the extract

`Scene::registry` (EnTT) holds every object and light as an entity. The
renderer is kept apart from it by `render/extract`, which copies what is
drawn into a flat `RenderList` once a frame; nothing in the renderer reads
the registry otherwise, so the sim can later run on its own threads.

- `Transform` is position (f64), rotation (f64 quat), scale (f32) and a
  parent, local to the parent. **Scale is not inherited**: it sizes the
  entity's own mesh, and a child's position is an unscaled offset in the
  parent's rotated frame, since inherited uneven scale under a rotated child
  is shear, which the triple cannot hold. Scaling an assembly means scaling
  each part and offset, as spawning a model does. Scale must be positive.
- `propagate_transforms` writes `WorldTransform` for every entity, each
  composed once a pass by walking up to the nearest ancestor done this pass.
  `Scene::update` runs it after animation. A chain deeper than 32 is cut as
  a cycle; a missing parent leaves children as roots.
- In space the pass begins at the player's ship (`Scene::compose`): she is at the middle of the
  scene, not turned with her, and the bodies above her are placed from there, upward. So the
  camera and the cockpit come out of small numbers, the same wherever she is, and the Sun's
  distance enters only what is as far away. A `WorldTransform` is therefore good for one frame:
  keep a `Transform`, or a place from a body (`world/orbits`), never a `WorldTransform`.
- A spot light faces its entity's -Z (`look_rotation`). The camera is an
  entity too, a `Transform` and a `Camera`, looking down -Z; parented, it
  rides along. The extract copies its pose and lens into `CameraView`.
- Stars and bodies are entities (`world/bodies.hpp`). A `Star` is luminous
  intensity and colour, not drawn. A `Body` is a radius, its centre in the
  entity's frame, its environment and its surface gravity. The extract picks
  the brightest star and the nearest body at the camera.
- An object's GPU slot is its index in this frame's `RenderList`, not stable
  across frames; per-object renderer state is keyed by entity
  (`Renderer::previous_models_`, last frame's model matrices for motion).
- Mesh bounds come from `MeshAsset`, kept after the vertices go to the GPU.
- EnTT's registry header is in the PCH.

## Assets

`AssetManager` owns every asset, a slot each, reached by typed generational
handles (`assets/handle.hpp`). It is Vulkan-free and main-thread only; loading
runs on the one `AssetWorker`, whose job returns a finishing closure that
`AssetManager::update()` runs on the main thread.

- CPU data reaches the renderer through ready queues (`take_ready_meshes`,
  `take_ready_textures`, after the acquire), is uploaded within the staging
  budget and freed. Residency is the renderer's, by handle index.
- A material has no data and no GPU state: up to five texture handles and
  tiling. Until every texture it names has landed, the object draws with its
  flat factors, and emission is held at zero (or its factor would light the
  whole surface). A material never samples a half-uploaded set.
- Loads are deduplicated: ambientCG sets by name, models by path, textures by
  a key naming what they decode from: the image file and how its texels are
  read, or for an ORM both files and the occlusion strength. So models that
  name the same image files share them, as the Vera Rubin's fifteen do. An image
  embedded in a glTF is keyed by that file and its index, and is not shared.
- Models load on the worker and spawn deferred: `Scene::spawn` makes the root
  with a `ModelSpawn`, and `Scene::update` instantiates the nodes the frame
  the model is Ready. A model that fails leaves its root empty.
- Models Ready in one frame are instantiated in the order they were asked for,
  which is the order the worker finishes them in. So entities, and the bodies
  physics makes from them, come in one order however loading falls across
  frames. `settle` waits for `Scene::spawning()` to end.
- One asset worker, on purpose: the cores are for terrain meshing, which is
  far heavier. A job that throws fails its asset; an exception leaving a
  `jthread` is `std::terminate`.
- Every texture streams, texture by texture in completion order within the
  budget. Slots are registered the frame their copies are recorded. Mips are
  blitted on the GPU; an `_SRGB` blit filters in linear space.
- One sampler for every material: trilinear, repeat, anisotropic
  (`kMaxAnisotropy`).

## Textures and UVs

Ten CC0 ambientCG sets in `assets/textures/`, 1K JPGs, credited in
`CREDITS.md`, read from the source tree through `ENCKE_ASSET_DIR`. Each set is
three RGBA8 textures: albedo `_SRGB`, normal `UNORM` (OpenGL convention),
ORM `UNORM` packed on the CPU (occlusion 1 and metalness 0 where the set has
no map). Factors multiply what is sampled; an untextured object
(`kNoTexture`) uses the factors as its material. Occlusion goes into the
G-buffer's albedo alpha and affects ambient only.

- `Vertex` is position, normal, tangent (w the bitangent sign), UV: 48 bytes.
  `cross(normal, tangent.xyz) * w` points to the top of the image, and v runs
  down it, which is what a `NormalGL` green channel means.
- Mesh UVs are metres at the mesh's unit scale; the G-buffer stretches them
  by the object's scale, and `Object::texture_scale` folds in the tile size,
  so a 12 m tower and a 12 cm leg texture at one density.
- Terrain UVs are a cube projection from the body's centre, less a whole
  number of 16 m periods (`kUvPeriod`) from the chunk's corner in f64. **The
  offset is load-bearing**: without it UVs reach thousands of kilometres,
  where f32 steps by a hundred texels, and the texture swam as the view
  turned. Tiles and period are powers of two.
- A glTF material is non-tiling (UVs 0..1 over an atlas); the renderer sends
  a texture scale of 1. `MaterialAsset::tiling` decides.
- **A second UV set is for occlusion alone**: baked for one model, over maps
  that tile on the first. A glTF asks for it with `"texCoord": 1` on its
  `occlusionTexture`; any other map that does is logged and read with
  `TEXCOORD_0`. The map is a texture of its own
  (`MaterialAsset::second_uv_occlusion`), of any size, since occlusion packed
  into the ORM is read with the ORM's UVs, and it multiplies the ORM's. The set
  loads only if a material reads it, and goes to the GPU in the
  `TerrainVertex` stream; `Object::morph_masks` flag 64 says so to the shader,
  its x the map. A primitive without the set its material asks for is logged
  and read with its first. Normal maps stay on the first set: a mesh has one
  set of tangents.
- Normal strength is hardcoded at 2 in `gbuffer.slang`, chosen by eye.

## glTF

`load_gltf` keeps the default scene's node tree. Each mesh is converted once,
in its own space, if a node uses it; spawning makes an entity per node,
parented as in the file under one root, and an entity per primitive with the
`Renderable`. A mesh used by eight nodes is eight draws from one range.

- A file's numbers are checked before anything is read through them, and a
  model with a bad one does not load: an accessor that is missing, of the
  wrong type, not one per vertex, or reaching past its buffer view; indices
  past the vertices; a material, mesh or scene the file does not have; a
  node in the tree twice. `fastgltf::validate` is not used: it refuses files
  this loader takes, such as a texture without a core image.
- **Sparse accessors are refused**, a rule the checks brought and not one
  glTF has: a correct file that uses them fails with `gltf: <attribute> is
  a sparse accessor, which is not supported`, then `model <name> did not
  load`, and its root stays empty. Before the checks such files loaded.
  They were refused instead of checked because a sparse accessor has an
  index list and a value list in buffer views of their own, each needing
  the bounds checks `checked_accessor` does for the base; no model in the
  repository uses one. If a model that used to load stops, or a modder's
  exporter writes them (morph targets, or an option to shrink the file),
  that message is what to search the log for, and the fix is to check
  `accessor.sparse`'s two views and its indices against `count` in
  `checked_accessor` in place of the refusal.
- glTF inherits scale and `Transform` does not, so each node's model-space
  matrix is composed the glTF way, split into position, rotation and scale,
  and made relative to its parent's again. Shear is logged and dropped.
- A mirroring node transform is logged and drawn with the wrong winding;
  fixing it needs `vkCmdSetFrontFace` and a separate draw.
- `alphaMode` `MASK` cuts holes where the base colour's alpha is under
  `alphaCutoff` (`docs/renderer.md`). `BLEND` is logged and drawn opaque. The
  colour under the holes should be the bars' own, or mipmaps mix it into them.
  Colliders are the triangles whole: a grating can be stood on, and nothing
  fits through its holes.
- `doubleSided` counts on a `MASK` material, and on no other: Blender sets it
  on every material with culling off by default.
- Node extras read: `joint` (`ModelNode::moving`), and with it `axis` (`ModelNode::joint`,
  below), `physics`
  (`"convex_hull"`, or `"box"` with `half_extents`) as `ModelNode::shape`,
  and `"screen": "seat_dome"` with `fov_deg` and `el_deg` as `ModelNode::dome`,
  whose parts get a `ViewScreen`. A shape node is never drawn and is left
  out of the bounds.
- **A node with an `asset` extra is a marker**: another model goes there, the
  file it names beside this one, without `.gltf`. It loads with the model
  (`ModelNode::asset`) and is spawned at the node, colliding and lit as the model
  the marker is in, markers of its own included; one that leads back to a model
  it is inside of is logged and left empty. An attachment that names the node
  goes there in its place, which is how the Vera Rubin's seats collide as hulls
  while her decks are triangles.
- `ModelSpawn` can fit the model to a size, rest it on its root, scale its
  emission to a luminance, attach further models at named nodes (the
  torchship's seats), and say how its parts collide and which ship its shape
  nodes belong to; see `docs/physics.md`.
- **A part with a joint can be moved** by the game: `"joint"` is `"hinge"` or `"slide"` and
  `"axis"` one of the node's own, such as `"-Y"`. The ship's file names it under `moves` with a
  gauge, and each frame the mods give one number for it, metres or degrees **from how it was
  modelled** (`MovingPart`, `Scene::set_moves`). The limits in the extras are not read: the
  ship's file says how far.
  - `carrier` has a part go along with another beside it, for the Vera Rubin's feet, which her
    file does not hang from her legs.
  - Nothing moves until every model is in, because the physics takes its shapes from the parts
    as they were modelled. What collides stays there.
  - The pilot's eyes go with the view dome of their seat: `Scene::pilot_eye` is worked out
    again each time, and `SeatCamera::move` takes it.
  - Only the ship the player flies moves anything. Another stands as she was modelled, which
    has the Vera Rubin on her legs in the field.
  - `scenarios/moving_parts.json`.
- A part's triangles stay on the CPU as `ModelPart::collision` after its
  vertices go to the GPU.
- `assets/models/SecondUv/` is synthetic, written by its `make.py`: panels for
  the second UV set, which `gltf_test.cpp` loads. Two of them have the same
  occlusion, one by each set; `scenarios/second_uv.json` and `first_uv.json`
  draw them at one place, and must capture the same bytes.
- `assets/models/Fence/` likewise, a chain-link fence for holes, drawn by
  `scenarios/fence.json`, and `GratedFloors/`, three grated floors round a
  column, lit through each other by lamps alone in `grated_floors.json`.
- `mods/base/models/vera-rubin/` is the player's ship in space, and is to replace
  the torchship, which is left in the field.
  `VERA_RUBIN.md` there is her manual, written by her exporter with the rest of
  the folder: never edit any of it here. `ships/vera_rubin.json` is what the game
  makes of her, and `scenarios/vera_rubin.json` looks at her. The game's
  `scenes/field_vera_rubin.json` stands her in the field in the torchship's place,
  for scenarios whose settings say `"game": "field_vera_rubin"`.

## The scenes

`SceneKind`, chosen at startup: `--scene space`, the default, or `--scene
field`. A scenario's is the field unless its settings say `"scene": "space"`,
and files of different scenes cannot share a process (`run.ps1` splits them).
The terrain is parked, not removed: only the field has it, and in space the
octree is never updated, so nothing is meshed, baked or loaded for it.

### Space

`Scene::build_space` makes nothing but the unit meshes. What is there comes from the
game, in `mods/base/scenes/space.json`, through `Scene::add_star`, `add_body` and
`add_ship` (`render/scene_game.cpp`; `docs/mods.md` has the way there): the Vera Rubin
in a circular orbit 400 km up, nose on the horizon, over an Earth that is one finely tessellated
sphere of a flat colour under its atmosphere. The Sun is the top of a tree: the Earth goes round
it, the Moon round the Earth, and a ship is the child of the body that pulls on her
(`docs/physics.md`, In space). They begin where the field has them. `origin()` and
`rotation()` are the ship's pose at the start, from the body that `frame()` names. The camera
is a child of the ship. `scenarios/flight.json`; flying is in `docs/physics.md`.

Bodies a scenario spawns there are at rest in the ship's cube (`docs/physics.md`).

`space_moon.json` has her 100 km over the Moon and `space_to_moon.json` on her way there, for
scenarios and tests; no menu offers them. The planets' plain spheres are placeholders for
procedural bodies.

### The field

`Scene::build_test_planet` (`render/scene_field.cpp`): the Earth is a terrain body
(`terrain::example_planet`) whose entity is a radius below `kWorldOrigin`, so
`kWorldOrigin` is its north pole. The field stands on a site 930 km from the
pole in a valley of sand and gravel (`kSiteEye`, `kSiteHeading`).

- The scene has a frame: `origin()` is the middle of the floor and
  `rotation()` takes +Y to the ground's radial up there. Everything is
  authored in it; scenario positions are in it.
- The floor is a `terrain::Flatten` 64 m across, blended over 48, at the mean
  height of the ground under it. Objects are stood on the ground under them
  (`Scene::grounded`).
- The Sun is fixed to the Earth, 12 degrees north of the equator, 20 degrees
  up over the floor. The Moon is at its real radius and distance, placed from
  the Sun at first quarter and 5.145 degrees north of the ecliptic.
- The helmet (Khronos DamagedHelmet) sits on the table. The torchship
  stands on its tail south of the field, put there by the game
  (`mods/base/scenes/field.json`). Its exterior and interior are children of
  the ship's root, the seats attached at the interior's nodes. `ENGINE.md` and
  `SCREENS.md`, in `mods/base/models/torchship/`, are the export's conventions.
- `Scene::sensor` is the camera the view domes show, parented to the ship
  10 cm past its bow spike, looking along the ship's +Y (the direction of
  travel) with the ship's -Z its up: the pilot's view lying back for a
  burn. The dome's middle, at 15 degrees elevation, is 15 degrees off the
  bow. Its rotation is what the screens show as ahead, whatever the dome's
  hinge does. Both bridge domes show it, the
  same picture the same way round. `scenarios/dome.json`.

## Known gaps

- Only meshes can be freed; textures, materials and models are never
  evicted or reference counted.
- `std::function` holds every job (clang64's libc++ has no
  `move_only_function`), so captures must be copyable; bulky data goes
  through a `shared_ptr`.
- A texture's data waits in memory until there is room to stage it, with no
  cap; a texture larger than the budget never lands (no mip-by-mip upload).
- Terrain chunks are the only entities destroyed; a destroyed parent's
  children becoming roots is untested. The render list is rebuilt and fully
  re-uploaded every frame.
- ambientCG sets and tile sizes are requested in code, not material files.
