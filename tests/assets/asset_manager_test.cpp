#include "core/pch.hpp"

#include "assets/asset_manager.hpp"

#include "assets/small_models.hpp"

#include <catch2/catch_test_macros.hpp>

namespace encke
{
    namespace
    {
        using small_models::Folder;
        using small_models::load_all;

        constexpr char const* kTriangle = R"({ "name": "part", "mesh": 0 })";

        // The same white texel, inside the file.
        constexpr char const* kEmbedded =
            "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5E"
            "rkJggg==";

        MaterialAsset const& material_of(AssetManager const& assets, ModelHandle model)
        {
            return *assets.material(assets.model(model)->model->meshes.at(0).parts.at(0).material);
        }
    }

    // The images need not be there to be known as the same file.
    TEST_CASE("models that name the same image file share its textures", "[assets]")
    {
        Folder const folder;
        folder.add("one", kTriangle, 1, "skin.png");
        folder.add("two", kTriangle, 1, "./skin.png");
        folder.add("other", kTriangle, 1, "bark.png");

        AssetManager      assets;
        ModelHandle const one   = assets.load_model(folder.file("one"));
        ModelHandle const two   = assets.load_model(folder.file("two"));
        ModelHandle const other = assets.load_model(folder.file("other"));
        assets.start();
        REQUIRE(load_all(assets));

        CHECK(material_of(assets, one).albedo == material_of(assets, two).albedo);
        CHECK(material_of(assets, one).orm == material_of(assets, two).orm);
        CHECK_FALSE(material_of(assets, one).albedo == material_of(assets, one).orm);
        CHECK_FALSE(material_of(assets, one).albedo == material_of(assets, other).albedo);
        CHECK_FALSE(material_of(assets, one).orm == material_of(assets, other).orm);
    }

    TEST_CASE("an embedded image is its own model's", "[assets]")
    {
        Folder const folder;
        folder.add("one", kTriangle, 1, kEmbedded);
        folder.add("two", kTriangle, 1, kEmbedded);

        AssetManager      assets;
        ModelHandle const one = assets.load_model(folder.file("one"));
        ModelHandle const two = assets.load_model(folder.file("two"));
        assets.start();
        REQUIRE(load_all(assets));

        CHECK_FALSE(material_of(assets, one).albedo == material_of(assets, two).albedo);
        CHECK(assets.texture(material_of(assets, one).albedo)->state == AssetState::Ready);
    }

    TEST_CASE("a marker's model is loaded once, however it is asked for", "[assets]")
    {
        Folder const folder;
        folder.add("host",
                   R"({ "name": "part", "mesh": 0 },
                      { "name": "Seat_A", "extras": { "asset": "seat" } },
                      { "name": "Seat_B", "extras": { "asset": "seat" } })",
                   3, "skin.png");
        folder.add("seat", kTriangle, 1, "skin.png");

        AssetManager      assets;
        ModelHandle const host = assets.load_model(folder.file("host"));
        assets.start();
        REQUIRE(load_all(assets));

        vector<ModelNode> const& nodes = assets.model(host)->model->nodes;
        CHECK_FALSE(nodes.at(0).asset);
        REQUIRE(nodes.at(1).asset);
        CHECK(nodes.at(1).asset == nodes.at(2).asset);
        CHECK(assets.model(nodes.at(1).asset)->state == AssetState::Ready);
        CHECK(assets.load_model(folder.file("seat")) == nodes.at(1).asset);
    }
}
