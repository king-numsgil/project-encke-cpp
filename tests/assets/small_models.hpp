#pragma once

#include "assets/asset_manager.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <thread>

namespace encke::small_models
{
    // A folder of glTFs, gone with this. Each has one triangle, one material
    // and whatever nodes a test gives it.
    class Folder
    {
    public:
        // Its own name: ctest may run several of these tests at once.
        Folder()
            : path_(std::filesystem::temp_directory_path() /
                    ("encke_small_models_" + std::to_string(std::random_device{}())))
        {
            std::filesystem::create_directories(path_);
        }

        ~Folder()
        {
            std::error_code ignored;
            std::filesystem::remove_all(path_, ignored);
        }

        Folder(Folder const&)            = delete;
        Folder& operator=(Folder const&) = delete;

        string file(string const& name) const { return (path_ / (name + ".gltf")).string(); }

        // `nodes` is what goes between the brackets, a node or more; every one
        // of `count` is a root. Mesh 0 is the triangle, coloured by `image`.
        void add(string const& name, string const& nodes, u32 count, string const& image) const
        {
            string roots;
            for (u32 node = 0; node < count; ++node)
            {
                roots += (node == 0 ? "" : ", ") + std::to_string(node);
            }
            std::ofstream{file(name), std::ios::binary}
                << R"({ "asset": { "version": "2.0" }, "scene": 0, "scenes": [{ "nodes": [)" << roots
                << R"(] }], "nodes": [)" << nodes << R"(],
                    "meshes": [{ "primitives": [{ "attributes": { "POSITION": 0 }, "material": 0 }] }],
                    "materials": [{ "name": "Skin", "pbrMetallicRoughness": {
                        "baseColorTexture": { "index": 0 }, "metallicRoughnessTexture": { "index": 0 } } }],
                    "textures": [{ "source": 0 }],
                    "images": [{ "uri": ")"
                << image << R"(" }],
                    "accessors": [{ "bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
                                    "min": [0, 0, 0], "max": [1, 1, 0] }],
                    "bufferViews": [{ "buffer": 0, "byteLength": 36 }],
                    "buffers": [{ "byteLength": 36, "uri": "data:application/octet-stream;base64,)"
                << "AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA" << R"(" }] })";
        }

    private:
        std::filesystem::path path_;
    };

    // Until nothing is loading; false if that takes ten seconds.
    inline bool load_all(AssetManager& assets)
    {
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds{10};
        while (!assets.idle())
        {
            if (std::chrono::steady_clock::now() > deadline)
            {
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
            assets.update();
            assets.take_ready_meshes();
            assets.take_ready_textures();
        }
        return true;
    }
}
