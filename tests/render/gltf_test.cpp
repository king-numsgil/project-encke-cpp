#include "core/pch.hpp"

#include "render/gltf.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace encke
{
    namespace
    {
        // Three panels: see assets/models/SecondUv/make.py.
        string second_uv_path()
        {
            return asset_path("models/SecondUv/second_uv.gltf");
        }

        GltfPrimitive const& panel(GltfModel const& model, size_t index)
        {
            return model.meshes.at(index).primitives.at(0);
        }

        vector<f32vec2> first_uvs(GltfPrimitive const& primitive)
        {
            vector<f32vec2> uvs;
            for (Vertex const& vertex : primitive.vertices)
            {
                uvs.push_back(vertex.uv);
            }
            return uvs;
        }

        // The panels' file with every `from` made `to`, gone with this.
        struct Edited
        {
            std::filesystem::path path = std::filesystem::temp_directory_path() / "encke_gltf_test.gltf";

            Edited(string const& from, string const& to)
            {
                std::ostringstream text;
                text << std::ifstream{second_uv_path(), std::ios::binary}.rdbuf();
                string edited = text.str();
                for (size_t at = edited.find(from); at != string::npos; at = edited.find(from, at + to.size()))
                {
                    edited.replace(at, from.size(), to);
                }
                std::ofstream{path, std::ios::binary} << edited;
            }

            ~Edited()
            {
                std::error_code ignored;
                std::filesystem::remove(path, ignored);
            }

            Edited(Edited const&)            = delete;
            Edited& operator=(Edited const&) = delete;
        };
    }

    TEST_CASE("occlusion on the second UV set is kept apart, with its UVs", "[gltf]")
    {
        GltfModel model;
        REQUIRE(load_gltf(second_uv_path(), model));
        REQUIRE(model.meshes.size() == 3);
        REQUIRE(model.materials.size() == 3);

        // Tiled: roughness packed on its own, occlusion beside it.
        GltfMaterial const& tiled = model.materials[0];
        CHECK_FALSE(tiled.orm.occlusion.has_value());
        CHECK(tiled.orm.metal_rough == 2u);
        CHECK(tiled.second_uv_occlusion.occlusion == 0u);
        CHECK_FALSE(tiled.second_uv_occlusion.metal_rough.has_value());
        CHECK(tiled.second_uv_occlusion.occlusion_strength == 0.9f);

        // Packed: the first set, as ever.
        GltfMaterial const& packed = model.materials[2];
        CHECK(packed.orm.occlusion == 0u);
        CHECK(packed.orm.occlusion_strength == 0.9f);
        CHECK_FALSE(packed.second_uv_occlusion.any());

        // The packed panel's first UVs are the others' second.
        vector<f32vec2> const atlas = first_uvs(panel(model, 2));
        CHECK(panel(model, 0).second_uvs == atlas);
        CHECK(panel(model, 1).second_uvs == atlas);
        CHECK(first_uvs(panel(model, 0)) != atlas);
        CHECK(panel(model, 2).second_uvs.empty());
    }

    TEST_CASE("a second UV occlusion decodes to red alone, at its strength", "[gltf]")
    {
        GltfModel model;
        REQUIRE(load_gltf(second_uv_path(), model));

        Pixels alone;
        Pixels packed;
        REQUIRE(decode_gltf_orm(*model.images, model.materials[0].second_uv_occlusion, alone));
        REQUIRE(decode_gltf_orm(*model.images, model.materials[2].orm, packed));
        CHECK(alone.width == 256);
        CHECK(alone.rgba == packed.rgba);
        CHECK(alone.rgba[1] == 255);
        CHECK(alone.rgba[2] == 255);
    }

    TEST_CASE("a mesh without the second UV set its material wants uses its first", "[gltf]")
    {
        Edited const file{"TEXCOORD_1", "_UNKNOWN_1"};
        GltfModel    model;
        REQUIRE(load_gltf(file.path.string(), model));
        CHECK(panel(model, 0).second_uvs == first_uvs(panel(model, 0)));
    }

    TEST_CASE("a second UV set no material reads is not loaded", "[gltf]")
    {
        Edited const file{"\"texCoord\": 1", "\"texCoord\": 0"};
        GltfModel    model;
        REQUIRE(load_gltf(file.path.string(), model));
        CHECK(panel(model, 0).second_uvs.empty());
        CHECK(model.materials[1].orm.occlusion == 0u);
        CHECK_FALSE(model.materials[1].second_uv_occlusion.any());
    }

    TEST_CASE("occlusion on a third UV set is read with the first", "[gltf]")
    {
        Edited const file{"\"texCoord\": 1", "\"texCoord\": 2"};
        GltfModel    model;
        REQUIRE(load_gltf(file.path.string(), model));
        CHECK(model.materials[1].orm.occlusion == 0u);
        CHECK(panel(model, 1).second_uvs.empty());
    }
}
