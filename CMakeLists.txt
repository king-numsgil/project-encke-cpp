cmake_minimum_required(VERSION 3.25)
project(encke LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Routes operator new/delete, SDL and Vulkan host allocations through mimalloc.
# See src/core/memory.cpp. Off under the sanitizers -- ASan cannot instrument
# what it does not allocate, so leaving this on there trades heap diagnostics
# for allocator throughput, which is the wrong way round in a debug build.
option(ENCKE_USE_MIMALLOC "Route allocations through mimalloc" ON)

# A build to send to people: assets/ and .NET beside the executable, a log file
# instead of a console, and the rest of what it writes in the user's folder
# (src/platform/paths.hpp). The `package` preset turns it on, for the target
# encke alone, and package/package.ps1 puts the files together.
option(ENCKE_PACKAGED "Build for a package instead of this machine" OFF)

# How far a Debug build is optimised, with GCC and Clang. -Og keeps variables
# and steps readable in a debugger; clang-sanitize, which runs the scenarios,
# asks for -O2.
set(ENCKE_DEBUG_OPTIMIZATION "-Og" CACHE STRING "Optimization flag of Debug builds (GCC and Clang)")

# Shaders are Slang, compiled to SPIR-V at build time. slangc ships with the
# Vulkan SDK, so it costs no extra dependency -- but it does mean the build
# needs the SDK, where everything else comes from the vcpkg manifest. That is a
# deliberate trade; fail here rather than at link time with something cryptic.
find_program(ENCKE_SLANGC
    NAMES slangc
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin"
    DOC "Slang compiler, shipped with the Vulkan SDK"
)
if(NOT ENCKE_SLANGC)
    message(FATAL_ERROR
        "slangc not found. It ships with the Vulkan SDK -- install the SDK and make sure "
        "VULKAN_SDK is set, or put slangc on PATH.")
endif()

# The game is a C# mod (docs/mods.md), so building it needs the .NET SDK. The
# version is checked here, or `dotnet build` would complain of a target
# framework it does not know.
find_program(ENCKE_DOTNET dotnet
    HINTS "$ENV{DOTNET_ROOT}" "$ENV{ProgramFiles}/dotnet"
    DOC "The .NET command line, from the .NET 10 SDK or newer"
)
if(ENCKE_DOTNET)
    execute_process(
        COMMAND "${ENCKE_DOTNET}" --version
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE ENCKE_DOTNET_VERSION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
endif()
if(NOT ENCKE_DOTNET OR ENCKE_DOTNET_VERSION VERSION_LESS 10)
    message(FATAL_ERROR
        "The .NET 10 SDK was not found (dotnet is \"${ENCKE_DOTNET}\", version \"${ENCKE_DOTNET_VERSION}\"). "
        "Get it from https://dotnet.microsoft.com/download")
endif()

find_package(Vulkan REQUIRED)
find_package(volk CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(SDL3_image CONFIG REQUIRED)
find_package(SDL3_ttf CONFIG REQUIRED)
find_package(fastgltf CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(cpuinfo CONFIG REQUIRED)
find_package(EnTT CONFIG REQUIRED)
# The overlay port in ports/fastnoise2: patched for a lattice offset, AVX2
# only, strict floating point.
find_package(FastNoise2 CONFIG REQUIRED)
# The overlay port in ports/joltphysics: double precision, cross-platform
# deterministic. Jolt::Jolt carries its JPH_* defines to whatever links it.
find_package(Jolt CONFIG REQUIRED)
# JSON by compile-time reflection: aggregates read and write without
# per-field glue. Header-only.
find_package(glaze CONFIG REQUIRED)

# Header-only, and the port installs no CMake package: just the header.
find_path(BS_THREAD_POOL_INCLUDE_DIR BS_thread_pool.hpp REQUIRED)

set(CPM_SOURCE_CACHE "${CMAKE_SOURCE_DIR}/.cpm" CACHE PATH
    "Shared download cache so each build directory does not refetch sources")
include(cmake/CPM.cmake)

if(ENCKE_USE_MIMALLOC)
    # Built via CPM rather than vcpkg, because mimalloc 3.x needs a build-time
    # define that vcpkg cannot deliver. Its CMake sets MI_MINGW_UCRT64 only from
    # $ENV{MSYSTEM}, and vcpkg scrubs the environment for port builds (the
    # triplet passes through PATH alone). Without it, mingw ends up with two
    # process-init paths -- a DLL_PROCESS_ATTACH callback registered through
    # data sections plus a constructor attribute -- and mimalloc aborts on
    # startup with `assertion failed: "mi_out_default == NULL"`.
    CPMAddPackage(
        NAME mimalloc
        GITHUB_REPOSITORY microsoft/mimalloc
        VERSION 3.6.1
        OPTIONS
            "MI_BUILD_SHARED OFF"
            "MI_BUILD_STATIC ON"
            "MI_BUILD_OBJECT OFF"
            "MI_BUILD_TESTS OFF"
            "MI_OVERRIDE OFF"
            "MI_INSTALL_TOPLEVEL OFF"
    )

    foreach(mi_target mimalloc-static mimalloc)
        if(NOT TARGET ${mi_target})
            continue()
        endif()

        # The define upstream would have set itself given MSYSTEM. Removing this
        # reintroduces the double process-init and the startup assertion; it was
        # A/B'd on one build tree with nothing else changed. Its only other
        # effect upstream is a minject step on a dynamic test executable, which
        # is not built here.
        if(MINGW)
            target_compile_definitions(${mi_target} PRIVATE MI_MINGW_UCRT64=1)
        endif()

        # We do not maintain mimalloc, and building it in-tree puts its
        # diagnostics in our output where they would mask ours. GCC emits a
        # -Wstringop-overflow= false positive from its atomics at -O2.
        target_compile_options(${mi_target} PRIVATE -w)
    endforeach()
endif()

# --- Dear ImGui (docking branch) and ImPlot ------------------------------------

# CPM, not vcpkg. The vcpkg port's vulkan-binding links Vulkan::Vulkan, whose
# import library defines vkCreateInstance and friends as real symbols -- the same
# multiple-definition clash with volk that the encke target avoids below. So the
# sources are fetched bare and built here. ImPlot has to follow, because it must
# compile against this exact ImGui rather than vcpkg's.
#
# Only the SDL3 platform backend comes from upstream. The Vulkan renderer backend
# is a fork in src/ui/imgui_vulkan, version-locked to this tag.
#
# Docking branch for the docking and multi-viewport features. Neither is enabled
# yet; taking the branch now keeps a later switch from being a dependency change.
CPMAddPackage(
    NAME imgui
    GITHUB_REPOSITORY ocornut/imgui
    GIT_TAG v1.93.0-docking
    DOWNLOAD_ONLY YES
)

CPMAddPackage(
    NAME implot
    GITHUB_REPOSITORY epezent/implot
    GIT_TAG v1.1
    DOWNLOAD_ONLY YES
)

add_library(encke_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    # The Vulkan renderer backend is not built from here: encke carries a fork
    # of it in src/ui/imgui_vulkan, on VMA and the bindless set.
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp

    ${implot_SOURCE_DIR}/implot.cpp
    ${implot_SOURCE_DIR}/implot_demo.cpp
    ${implot_SOURCE_DIR}/implot_items.cpp
)

# SYSTEM, so our -Wold-style-cast and -Wconversion do not fire inside their
# headers wherever encke includes them.
target_include_directories(encke_imgui SYSTEM PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    ${implot_SOURCE_DIR}
)

# PUBLIC, so encke sees the same declarations the library was built with.
target_compile_definitions(encke_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)

target_link_libraries(encke_imgui PUBLIC SDL3::SDL3)

# Not ours to fix; keep their diagnostics out of our build output.
target_compile_options(encke_imgui PRIVATE -w)

# Everything but main(), as an object library so encke and the tests link the
# same objects. Not a static library: core/memory.cpp replaces operator new,
# and a static archive would link that object only if something happened to
# reference it, leaving a binary half on mimalloc.
add_library(encke_core OBJECT
    src/app.cpp
    src/app_crash.cpp
    src/app_input.cpp
    src/app_movement.cpp
    src/app_saves.cpp
    src/app_scenario.cpp
    src/app_ui.cpp

    src/config/config_json.cpp
    src/config/load.cpp

    src/assets/asset_manager.cpp
    src/assets/worker.cpp

    src/core/crash_report.cpp
    src/core/log.cpp
    src/core/memory.cpp
    src/core/sanitizers.cpp

    src/game/game.cpp
    src/game/game_world.cpp

    src/input/bindings.cpp
    src/input/capture.cpp
    src/input/control.cpp
    src/input/engine_actions.cpp
    src/input/input_map.cpp
    src/input/input_system.cpp
    src/input/layer.cpp
    src/input/layer_json.cpp
    src/input/modifiers.cpp
    src/input/sdl_input.cpp

    src/mods/dotnet.cpp
    src/mods/mod_host.cpp

    src/physics/character.cpp
    src/physics/collider_shapes.cpp
    src/physics/collision_ground.cpp
    src/physics/collision_view.cpp
    src/physics/cube.cpp
    src/physics/gravity.cpp
    src/physics/physics_world.cpp
    src/physics/rail.cpp
    src/physics/ship_flight.cpp
    src/physics/ship_spaces.cpp
    src/physics/space.cpp

    src/platform/cpu.cpp
    src/platform/frame_limiter.cpp
    src/platform/input_log.cpp
    src/platform/input_probe.cpp
    src/platform/joysticks.cpp
    src/platform/paths.cpp
    src/platform/thread.cpp
    src/platform/user_directory.cpp
    src/platform/window.cpp
    src/platform/worker_pool.cpp

    src/render/asset_streamer.cpp
    src/render/atmosphere_pass.cpp
    src/render/camera.cpp
    src/render/commands.cpp
    src/render/debug_lines.cpp
    src/render/extract.cpp
    src/render/fly_camera.cpp
    src/render/geometry_pool.cpp
    src/render/gltf.cpp
    src/render/material.cpp
    src/render/mesh.cpp
    src/render/pipeline.cpp
    src/render/pixels.cpp
    src/render/render_view.cpp
    src/render/renderer.cpp
    src/render/renderer_output.cpp
    src/render/renderer_record.cpp
    src/render/renderer_upload.cpp
    src/render/scene.cpp
    src/render/scene_bodies.cpp
    src/render/scene_field.cpp
    src/render/pointing.cpp
    src/render/scene_models.cpp
    src/render/scene_game.cpp
    src/render/seat_camera.cpp
    src/render/shadow_pass.cpp
    src/render/shadows.cpp
    src/render/view_options.cpp
    src/render/walk_camera.cpp

    src/scenario/runner.cpp
    src/scenario/scenario.cpp
    src/scenario/scenario_json.cpp

    src/terrain/benchmark.cpp
    src/terrain/chunk_grid.cpp
    src/terrain/chunk_mesh.cpp
    src/terrain/detail_noise.cpp
    src/terrain/ground.cpp
    src/terrain/ground_probe.cpp
    src/terrain/macro_field.cpp
    src/terrain/modifiers.cpp
    src/terrain/octree.cpp
    src/terrain/octree_jobs.cpp
    src/terrain/octree_lod.cpp
    src/terrain/octree_maps.cpp
    src/terrain/surface_map.cpp
    src/terrain/surface_nets.cpp
    src/terrain/terrain_field.cpp

    src/ui/image_window.cpp
    src/ui/imgui_layer.cpp
    src/ui/imgui_vulkan.cpp
    src/ui/input_window.cpp
    src/ui/instruments/dome_hud.cpp
    src/ui/instruments/dome_math.cpp
    src/ui/instruments/flight_data.cpp
    src/ui/instruments/instruments.cpp
    src/ui/instruments/page_painter.cpp
    src/ui/paint/font.cpp
    src/ui/paint/paint_vulkan.cpp
    src/ui/paint/painter.cpp
    src/ui/instruments/pages.cpp
    src/ui/stats_window.cpp
    src/ui/universe_menu.cpp

    src/vulkan/allocator.cpp
    src/vulkan/bindless.cpp
    src/vulkan/buffer.cpp
    src/vulkan/context.cpp
    src/vulkan/device.cpp
    src/vulkan/image.cpp
    src/vulkan/staging.cpp
    src/vulkan/swapchain.cpp
    src/vulkan/texture.cpp
    src/vulkan/timestamps.cpp

    src/world/bodies.cpp
    src/world/orbits.cpp
    src/world/transform.cpp
)

add_executable(encke src/main.cpp)
target_link_libraries(encke PRIVATE encke_core)

# Terrain must come out bit-identical on every machine for multiplayer. GCC
# in ISO mode already leaves a * b + c as two roundings, but clang fuses it
# into an FMA wherever -mfma allows, so the lattice split and the field would
# differ between the two compilers. FastNoise2 itself is built strict by its
# port.
set_source_files_properties(
    src/terrain/detail_noise.cpp
    src/terrain/macro_field.cpp
    src/terrain/modifiers.cpp
    src/terrain/surface_nets.cpp
    src/terrain/terrain_field.cpp
    PROPERTIES COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang>:-ffp-contract=off>"
)

target_include_directories(encke_core PUBLIC src)
target_include_directories(encke_core SYSTEM PRIVATE ${BS_THREAD_POOL_INCLUDE_DIR})

# Textures are read from the source tree, not copied beside the executable the
# way SPIR-V is: they are tens of megabytes, change rarely, and a copy per
# build directory would buy nothing on a development machine.
# A package does have a copy, and must not know this path.
target_compile_definitions(encke_core PUBLIC
    ENCKE_PACKAGED=$<BOOL:${ENCKE_PACKAGED}>
    $<$<NOT:$<BOOL:${ENCKE_PACKAGED}>>:ENCKE_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets">
)
if(ENCKE_PACKAGED)
    # No console, and no DLL of the toolchain's: libwinpthread is one otherwise.
    set_target_properties(encke PROPERTIES WIN32_EXECUTABLE ON)
    target_link_options(encke PRIVATE -static)
endif()

# What a run computes once and keeps: baked surface maps. In the source tree,
# gitignored, so every preset shares it: the GCC and clang builds bake the
# same bytes, and a file from a build that did not would fail its canaries
# and be baked over. `encke --clear-cache` empties it.
target_compile_definitions(encke_core PUBLIC
    $<$<NOT:$<BOOL:${ENCKE_PACKAGED}>>:ENCKE_CACHE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/cache">
)

# --- shaders -----------------------------------------------------------------

# Lands beside the executable; the runtime resolves SPIR-V against
# SDL_GetBasePath() + "shaders/". A generator expression would be more precise
# but is not allowed in a custom command's OUTPUT, and the single-config
# generators used here put the executable directly in the binary directory.
set(ENCKE_SHADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")

# One .slang file yields one .spv holding every [shader(...)] entry point in it.
# -fvk-use-entrypoint-name keeps their names; without it they all become "main"
# and the pipeline cannot tell them apart.
function(encke_add_shader out_spv source)
    get_filename_component(shader_name "${source}" NAME_WE)
    set(spv "${ENCKE_SHADER_DIR}/${shader_name}.spv")

    add_custom_command(
        OUTPUT "${spv}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${ENCKE_SHADER_DIR}"
        COMMAND "${ENCKE_SLANGC}" "${CMAKE_CURRENT_SOURCE_DIR}/${source}"
                -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
                -target spirv
                -profile spirv_1_5
                -fvk-use-entrypoint-name
                # GLM is column-major and so is SPIR-V by default; Slang would
                # otherwise use HLSL's row-major and silently transpose every
                # matrix pushed from C++.
                -matrix-layout-column-major
                # 41012 is "profile implicitly upgraded": Slang's own capability
                # bookkeeping, not extra SPIR-V capabilities. The emitted module
                # is unchanged.
                # 39001 is "explicit binding overlap": lib/bindless.slang views
                # the sampler binding as both plain and comparison samplers on
                # purpose, which is legal descriptor aliasing in Vulkan.
                -warnings-disable 41012,39001
                -depfile "${spv}.d"
                -o "${spv}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${source}"
        # slangc writes the modules it imported here, so editing shaders/lib/*
        # rebuilds whatever imported it without listing dependencies by hand.
        DEPFILE "${spv}.d"
        COMMENT "slangc ${source}"
        VERBATIM
    )

    set(${out_spv} "${spv}" PARENT_SCOPE)
endfunction()

encke_add_shader(ENCKE_GBUFFER_SPV shaders/gbuffer.slang)
encke_add_shader(ENCKE_CLUSTER_SPV shaders/cluster_build.slang)
encke_add_shader(ENCKE_LIGHTING_SPV shaders/lighting.slang)
encke_add_shader(ENCKE_TONEMAP_SPV shaders/tonemap.slang)
encke_add_shader(ENCKE_DEBUG_VIEWS_SPV shaders/debug_views.slang)
encke_add_shader(ENCKE_IMGUI_SPV shaders/imgui.slang)
encke_add_shader(ENCKE_SHADOW_DEPTH_SPV shaders/shadow_depth.slang)
encke_add_shader(ENCKE_EXPOSURE_SPV shaders/exposure.slang)
encke_add_shader(ENCKE_ATMOSPHERE_SPV shaders/atmosphere.slang)
encke_add_shader(ENCKE_TAA_SPV shaders/taa.slang)
encke_add_shader(ENCKE_DEBUG_DRAW_SPV shaders/debug_draw.slang)
encke_add_shader(ENCKE_PLUME_SPV shaders/plume.slang)
encke_add_shader(ENCKE_PAINT_SPV shaders/paint.slang)

add_custom_target(encke_shaders DEPENDS
    "${ENCKE_GBUFFER_SPV}" "${ENCKE_CLUSTER_SPV}"
    "${ENCKE_LIGHTING_SPV}" "${ENCKE_TONEMAP_SPV}"
    "${ENCKE_DEBUG_VIEWS_SPV}" "${ENCKE_IMGUI_SPV}"
    "${ENCKE_SHADOW_DEPTH_SPV}" "${ENCKE_EXPOSURE_SPV}"
    "${ENCKE_ATMOSPHERE_SPV}" "${ENCKE_TAA_SPV}"
    "${ENCKE_DEBUG_DRAW_SPV}" "${ENCKE_PLUME_SPV}"
    "${ENCKE_PAINT_SPV}"
)
add_dependencies(encke encke_shaders)

# --- C# ----------------------------------------------------------------------

# Both sides of the boundary, from its one description. Committed, so that an
# IDE has them without a build and a change to the boundary shows in a diff.
# WireGen leaves a file alone when its text would be the same, hence the stamp.
set(ENCKE_WIRE_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/src/mods/wire.generated.hpp")
set(ENCKE_WIRE_CSHARP "${CMAKE_CURRENT_SOURCE_DIR}/managed/Encke.Api/Wire.generated.cs")
set(ENCKE_WIRE_STAMP "${CMAKE_CURRENT_BINARY_DIR}/wire.stamp")

add_custom_command(
    OUTPUT "${ENCKE_WIRE_STAMP}"
    BYPRODUCTS "${ENCKE_WIRE_HEADER}" "${ENCKE_WIRE_CSHARP}"
    COMMAND "${ENCKE_DOTNET}" build managed/WireGen/WireGen.csproj
            --nologo -v:quiet -tl:off -nodeReuse:false -c Release "-p:EnckeOutDir=${CMAKE_CURRENT_BINARY_DIR}"
    COMMAND "${ENCKE_DOTNET}" "${CMAKE_CURRENT_BINARY_DIR}/wire-gen/WireGen.dll"
            managed/wire.json "${ENCKE_WIRE_HEADER}" "${ENCKE_WIRE_CSHARP}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${ENCKE_WIRE_STAMP}"
    DEPENDS
        managed/wire.json
        managed/WireGen/CodeText.cs
        managed/WireGen/CppWriter.cs
        managed/WireGen/CSharpWriter.cs
        managed/WireGen/Program.cs
        managed/WireGen/WireDescription.cs
        managed/WireGen/WireGen.csproj
        managed/WireGen/WireType.cs
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Generating the .NET boundary"
    VERBATIM
)
add_custom_target(encke_wire DEPENDS "${ENCKE_WIRE_STAMP}")
add_dependencies(encke_core encke_wire)

# Every C# file, and every file of a mod, listed anew by each build: a new mod's
# folder is picked up by itself and a deleted one goes. The first output is
# never made, so the script always runs; the list's own time changes only when
# it does, and nothing after it runs otherwise.
set(ENCKE_MANAGED_LIST "${CMAKE_CURRENT_BINARY_DIR}/managed-inputs.txt")
add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/managed-inputs.always" "${ENCKE_MANAGED_LIST}"
    COMMAND "${CMAKE_COMMAND}" "-DOUT=${ENCKE_MANAGED_LIST}" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DDIRS=managed|mods|docs/modding/examples|tests/mods"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/list_files.cmake"
    # After WireGen, which writes one of them.
    DEPENDS "${ENCKE_WIRE_STAMP}"
    COMMENT "Looking for changed C#"
    VERBATIM
)

# managed/ and mods/ land beside the executable, where the engine looks.
set(ENCKE_MANAGED_STAMP "${CMAKE_CURRENT_BINARY_DIR}/managed.stamp")
add_custom_command(
    OUTPUT "${ENCKE_MANAGED_STAMP}"
    COMMAND "${ENCKE_DOTNET}" build managed/build.proj --nologo -v:minimal -tl:off -nodeReuse:false
            "-p:Configuration=$<IF:$<CONFIG:Debug>,Debug,Release>"
            "-p:EnckeOutDir=${CMAKE_CURRENT_BINARY_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${ENCKE_MANAGED_STAMP}"
    DEPENDS "${ENCKE_MANAGED_LIST}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building the C# side and the mods"
    VERBATIM
)
add_custom_target(encke_managed DEPENDS "${ENCKE_MANAGED_STAMP}")
add_dependencies(encke encke_managed)

# volk.h, SDL3 and glm are stable and heavy; our own code is not yet either.
# main.cpp is one file and includes the header directly, so encke has none.
target_precompile_headers(encke_core PRIVATE src/core/pch.hpp)

set_target_properties(encke_core encke PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET     "hidden"
)

target_link_libraries(encke_core PUBLIC
    # Headers only, never Vulkan::Vulkan. The import library for vulkan-1.dll
    # defines vkCreateInstance and friends as real symbols, and volk defines the
    # same names as function pointers -- linking both is a multiple-definition
    # error. volk loads the entry points at runtime instead.
    Vulkan::Headers volk::volk
    GPUOpen::VulkanMemoryAllocator
    SDL3::SDL3
    $<IF:$<TARGET_EXISTS:SDL3_image::SDL3_image-shared>,SDL3_image::SDL3_image-shared,SDL3_image::SDL3_image-static>
    $<IF:$<TARGET_EXISTS:SDL3_ttf::SDL3_ttf-shared>,SDL3_ttf::SDL3_ttf-shared,SDL3_ttf::SDL3_ttf-static>
    fastgltf::fastgltf
    glm::glm
    cpuinfo::cpuinfo
    EnTT::EnTT
    FastNoise2::FastNoise
    Jolt::Jolt
    glaze::glaze
    encke_imgui
)

# std::jthread needs the platform's thread library. MinGW brings it along
# implicitly and glibc 2.34+ folds it into libc, but older glibc does not: the
# build links, then the first thread throws "Enable multithreading to use
# std::thread: Operation not permitted". Correct and harmless everywhere.
find_package(Threads REQUIRED)
target_link_libraries(encke_core PUBLIC Threads::Threads)

# RegGetValueW, to find where .NET is installed.
if(WIN32)
    target_link_libraries(encke_core PUBLIC advapi32)
endif()

if(ENCKE_USE_MIMALLOC)
    target_link_libraries(encke_core PUBLIC
        $<IF:$<TARGET_EXISTS:mimalloc-static>,mimalloc-static,mimalloc>
    )

    # The C++ runtime must be linked statically, or mimalloc replaces
    # operator new only in code compiled into encke.exe. A replacement does
    # not reach into a DLL on Windows: libstdc++-6.dll keeps its own new,
    # which is malloc, so anything it allocates and encke's inlined code
    # frees crosses heaps. std::filesystem::path did exactly that and
    # corrupted mimalloc's pages; MI_DEBUG=FULL caught it as
    # "mi_free_size: invalid pointer". Statically linked, libstdc++'s
    # references to operator new resolve to mimalloc's like everything else.
    # PUBLIC, so every executable linking encke_core gets it, tests included.
    if(MINGW)
        target_link_options(encke_core PUBLIC -static-libstdc++ -static-libgcc)
    endif()
endif()

target_compile_definitions(encke_core PUBLIC
    ENCKE_USE_MIMALLOC=$<BOOL:${ENCKE_USE_MIMALLOC}>
)

target_compile_definitions(encke_core PUBLIC
    # volk owns every Vulkan entry point. Without this, vulkan.h declares
    # prototypes that link against the static loader and silently bypass volk,
    # and volk.h itself hard-errors if it sees vulkan.h included without it.
    VK_NO_PROTOTYPES

    GLM_FORCE_EXPLICIT_CTOR
    GLM_FORCE_SIZE_T_LENGTH
    GLM_FORCE_AVX2

    # Vulkan's clip space is depth 0..1. GLM defaults to OpenGL's -1..1, which
    # silently halves the usable depth range and breaks depth testing. This is
    # the one Vulkan-correctness flag GLM actually provides; the Y axis has no
    # equivalent and must be handled at the projection (see CLAUDE.md).
    GLM_FORCE_DEPTH_ZERO_TO_ONE

    # Unlocks the gtx/ extensions -- dual quaternions among them. They carry no
    # API stability promise across GLM releases.
    GLM_ENABLE_EXPERIMENTAL

    # Deliberately NOT GLM_FORCE_DEFAULT_ALIGNED_GENTYPES. It would not remove a
    # capability (packed_vec3 stays 12 bytes under it), it flips what vec3 means
    # by default -- and the mistakes are not symmetric. Aligned by default makes
    # a plain {vec3,vec3,vec2} vertex silently 48 bytes at offsets 0/16/32, so a
    # forgotten packed_vec3 corrupts GPU uploads; packed by default means a
    # forgotten aligned_vec4 only costs SIMD. Opt in per type via
    # glm::aligned_* (gtc/type_aligned.hpp) where SIMD or std140/std430 is
    # actually wanted.
)

target_compile_options(encke_core PUBLIC
    $<$<CXX_COMPILER_ID:GNU,Clang>:-mavx2 -mfma>
    $<$<CXX_COMPILER_ID:MSVC>:/arch:AVX2>

    # --- warnings: GCC / Clang ---
    $<$<CXX_COMPILER_ID:GNU,Clang>:
        -Wall -Wextra -Wpedantic -Wunused

        -Wreorder
        -Wignored-qualifiers
        -Wmissing-braces
        -Wreturn-type
        -Wswitch
        -Wuninitialized
        -Wmissing-field-initializers
        -Wshadow
        -Wconversion
        -Wsign-conversion
        -Wold-style-cast

        -Wno-switch-default
        -Wno-double-promotion
        -Wno-unknown-pragmas
        -Wno-unused-parameter
    >

    # --- warnings: GCC-specific ---
    $<$<CXX_COMPILER_ID:GNU>:
        -Wmaybe-uninitialized
        -Wno-literal-suffix
        -Wno-misleading-indentation
    >

    # --- optimization level override in Debug (GCC/Clang default to -O0) ---
    # Here and not in a preset's CMAKE_CXX_FLAGS, which this comes after.
    $<$<AND:$<CXX_COMPILER_ID:GNU,Clang>,$<CONFIG:Debug>>:${ENCKE_DEBUG_OPTIMIZATION}>

    # --- warnings: MSVC ---
    $<$<CXX_COMPILER_ID:MSVC>:
        /W4
        # /WX

        /wd4251   # class needs dll-interface to be used by clients of another class
        /wd4592   # symbol will be dynamically initialized (implementation limitation)
        /wd4201   # nonstandard extension: nameless struct/union (GLM does this)
    >

    # --- MSVC Release tuning ---
    $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:Release>>:/Gw /GL /GF>
    $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:RelWithDebInfo>>:/Gw /GL /GF>
)

target_compile_definitions(encke_core PUBLIC
    $<$<CXX_COMPILER_ID:GNU,Clang>:$<$<CONFIG:Debug>:_GLIBCXX_ASSERTIONS>>
    $<$<CXX_COMPILER_ID:MSVC>:_SCL_SECURE_NO_WARNINGS _CRT_SECURE_NO_WARNINGS>
)

# --- tests -------------------------------------------------------------------

enable_testing()

find_package(Catch2 3 CONFIG REQUIRED)
include(Catch)

add_executable(encke_tests
    tests/assets/asset_manager_test.cpp
    tests/core/crash_report_test.cpp
    tests/core/json_test.cpp
    tests/game/cockpit_test.cpp
    tests/game/moon_flight_test.cpp
    tests/game/orbit_flight_test.cpp
    tests/game/played_game.cpp
    tests/input/bindings_test.cpp
    tests/input/capture_test.cpp
    tests/input/control_test.cpp
    tests/input/input_system_test.cpp
    tests/input/layer_test.cpp
    tests/input/modifiers_test.cpp
    tests/mods/mod_host_test.cpp
    tests/physics/cube_test.cpp
    tests/physics/jolt_test.cpp
    tests/physics/physics_world_test.cpp
    tests/physics/ship_flight_test.cpp
    tests/platform/input_log_test.cpp
    tests/render/camera_test.cpp
    tests/render/gltf_test.cpp
    tests/render/instrument_atlas_test.cpp
    tests/render/pixels_test.cpp
    tests/render/pointing_test.cpp
    tests/render/scene_models_test.cpp
    tests/render/seat_camera_test.cpp
    tests/render/shadows_test.cpp
    tests/render/walk_camera_test.cpp
    tests/config/config_test.cpp
    tests/scenario/runner_test.cpp
    tests/scenario/scenario_test.cpp
    tests/terrain/detail_noise_test.cpp
    tests/terrain/fastnoise_allocator_test.cpp
    tests/terrain/modifiers_test.cpp
    tests/terrain/octree_test.cpp
    tests/terrain/perlin_reference.cpp
    tests/terrain/planet_test.cpp
    tests/terrain/surface_map_test.cpp
    tests/terrain/surface_nets_test.cpp
    tests/terrain/terrain_field_test.cpp
    tests/ui/dome_math_test.cpp
    tests/ui/font_test.cpp
    tests/ui/page_painter_test.cpp
    tests/ui/readings_test.cpp
    tests/world/bodies_test.cpp
    tests/world/orbits_test.cpp
    tests/world/transform_test.cpp
)

# Jolt is built cross-platform deterministic, which is -ffp-contract=off in
# the library; its maths is inline in headers, so every source that includes
# Jolt needs the same flag or clang fuses its multiply-adds here.
set_source_files_properties(
    src/physics/character.cpp
    src/physics/collider_shapes.cpp
    src/physics/collision_ground.cpp
    src/physics/collision_view.cpp
    src/physics/cube.cpp
    src/physics/gravity.cpp
    src/physics/physics_world.cpp
    src/physics/rail.cpp
    src/physics/ship_spaces.cpp
    src/physics/space.cpp
    tests/physics/jolt_test.cpp
    PROPERTIES COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang>:-ffp-contract=off>"
)

# Every flag, define and link option comes through encke_core, so the tests
# build exactly as the app does. Catch2WithMain supplies main().
target_link_libraries(encke_tests PRIVATE encke_core Catch2::Catch2WithMain)

# What tests share, by its full path from tests/.
target_include_directories(encke_tests PRIVATE tests)

# Its own, not REUSE_FROM encke_core: Catch2's include directories differ,
# and clang rejects a PCH built under other flags.
target_precompile_headers(encke_tests PRIVATE src/core/pch.hpp)

set_target_properties(encke_tests PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET     "hidden"
)

# PRE_TEST lists the tests when ctest runs rather than as a post-build step,
# so a build never executes the binary: under clang-sanitize that needs the
# ASan runtime DLL on PATH, which only a test run can be expected to set.
catch_discover_tests(encke_tests DISCOVERY_MODE PRE_TEST)

# The C# side's own tests, xUnit's, which need no engine. The Catch2 tests load
# the built mods.
add_dependencies(encke_tests encke_managed)
add_test(NAME managed
    COMMAND "${ENCKE_DOTNET}" test "${CMAKE_CURRENT_BINARY_DIR}/managed-tests/Encke.Tests.dll" --nologo
)
