#include "core/pch.hpp"

#include "platform/paths.hpp"
#include "ui/paint/font.hpp"
#include "ui/paint/painter.hpp"

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

namespace encke::paint
{
    namespace
    {
        std::filesystem::path const kFile = asset_directory() / "fonts" / "ProggyForever-Regular.ttf";

        u8 texel(Font const& font, Font::Letter const& letter, u32 x, u32 y)
        {
            return font.image()[size_t{letter.y + y} * Font::kImageSize + letter.x + x];
        }
    }

    TEST_CASE("letters are drawn once for each height, and lie within their line", "[font]")
    {
        Font font;
        REQUIRE(font.init(kFile));
        for (f32 const height : {16.0f, 22.19f, 32.0f, 80.0f, 300.0f})
        {
            CAPTURE(height);
            Font::Letter const capital = font.letter('H', height);
            Font::Letter const tail    = font.letter('g', height);
            CHECK(capital.width > 0);
            CHECK(capital.left >= 0);
            CHECK(capital.top >= 0);
            // The lowest tails hang a little under it, by roundings.
            CHECK(static_cast<f32>(tail.top) + static_cast<f32>(tail.height) <= height * 1.05f + 2.0f);

            // They stand on one line, and the tail hangs under it.
            Font::Letter const other = font.letter('E', height);
            CHECK(capital.top + static_cast<i32>(capital.height) == other.top + static_cast<i32>(other.height));
            CHECK(tail.top + static_cast<i32>(tail.height) > capital.top + static_cast<i32>(capital.height));

            // Every letter is as wide, in this font.
            CHECK(font.width("iii", height) == font.width("WWW", height));
            CHECK(font.width("WWW", height) == 3.0f * static_cast<f32>(capital.step));

            // Something is in it, black and white, and the next asking finds it there.
            u8 most = 0;
            for (u32 y = 0; y < capital.height; ++y)
            {
                for (u32 x = 0; x < capital.width; ++x)
                {
                    most = std::max(most, texel(font, capital, x, y));
                }
            }
            CHECK(most > 200);
            Font::Letter const again = font.letter('H', height);
            CHECK(again.x == capital.x);
            CHECK(again.y == capital.y);
        }
    }

    TEST_CASE("letters are as far apart as the pages were laid out for", "[font]")
    {
        // What ImGui made of the same font, which drew the displays before. 32 is
        // within a hundredth of a texel of the next. From 128 on ImGui no longer
        // keeps to whole texels.
        Font font;
        REQUIRE(font.init(kFile));
        ImGuiContext* const context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().DisplaySize = ImVec2{100.0f, 100.0f};
        ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        ImGui::GetIO().Fonts->AddFontDefaultVector();
        ImGui::NewFrame();
        for (f32 height = 8.0f; height < 128.0f; height += 1.0f)
        {
            CAPTURE(height);
            CHECK(static_cast<f32>(font.letter('0', height).step) ==
                  ImGui::GetFont()->GetFontBaked(height)->GetCharAdvance('0'));
        }
        ImGui::EndFrame();
        ImGui::DestroyContext(context);
    }

    TEST_CASE("what is new in the font's image is told once", "[font]")
    {
        Font font;
        REQUIRE(font.init(kFile));
        Font::Area const all = font.take_changed();
        CHECK(all.width == Font::kImageSize);
        CHECK(all.height == Font::kImageSize);
        CHECK(font.take_changed().width == 0);

        Font::Letter const a    = font.letter('a', 32.0f);
        Font::Letter const b    = font.letter('b', 48.0f);
        Font::Area const   both = font.take_changed();
        CHECK(both.x == a.x);
        CHECK(both.x + both.width == b.x + b.width);
        CHECK(both.height == std::max(a.height, b.height));
        font.letter('a', 32.0f);
        CHECK(font.take_changed().width == 0);

        // A space is nothing to draw, and still takes its room.
        Font::Letter const space = font.letter(' ', 32.0f);
        CHECK(space.width == 0);
        CHECK(space.step == a.step);
    }

    TEST_CASE("text of any kind is taken a character at a time", "[font]")
    {
        vector<u32> found;
        auto const  take = [&](string_view text) {
            found.clear();
            each_character(text, [&](u32 character) { found.push_back(character); });
            return found;
        };
        CHECK(take("") == vector<u32>{});
        CHECK(take("aé€") == vector<u32>{'a', 0xe9, 0x20ac});
        CHECK(take(string_view{"a\0b", 3}) == vector<u32>{'a', 0, 'b'});
        CHECK(take("\xff\xc3").size() <= 2);   // broken, and it still ends

        // One the font has not is a question mark.
        Font font;
        REQUIRE(font.init(kFile));
        CHECK(font.letter(0x1f680, 32.0f).width == font.letter('?', 32.0f).width);
    }

    TEST_CASE("a full image leaves letters out and nothing else", "[font]")
    {
        Font font;
        REQUIRE(font.init(kFile));
        u32 left_out = 0;
        for (f32 height = 512.0f; height > 490.0f; height -= 1.0f)
        {
            for (u32 character = 'A'; character <= 'Z'; ++character)
            {
                Font::Letter const letter = font.letter(character, height);
                REQUIRE(letter.x + letter.width <= Font::kImageSize);
                REQUIRE(letter.y + letter.height <= Font::kImageSize);
                CHECK(letter.step > 0);
                left_out += letter.width == 0 ? 1 : 0;
            }
        }
        CHECK(left_out > 0);
    }

    TEST_CASE("no font is an error and not a crash", "[font]")
    {
        Font font;
        CHECK_FALSE(font.init(asset_directory() / "fonts" / "nowhere.ttf"));
        CHECK(font.letter('a', 32.0f).width == 0);
        CHECK(font.width("abc", 32.0f) == 0.0f);
    }

    TEST_CASE("what is stretched keeps its place about the middle", "[font]")
    {
        Font    font;
        Painter painter{font};
        painter.box(f32vec2{10.0f}, f32vec2{20.0f}, 0);
        painter.stretched(100.0f, 2.0f, [&] {
            painter.box(f32vec2{110.0f, 10.0f}, f32vec2{120.0f, 20.0f}, 0);
            painter.line(f32vec2{100.0f, 0.0f}, f32vec2{100.0f, 10.0f}, 2.0f, 0);
        });
        REQUIRE(painter.shapes().size() == 3);
        CHECK(painter.shapes()[0].middle == f32vec2{15.0f});
        CHECK(painter.shapes()[1].middle == f32vec2{130.0f, 15.0f});
        CHECK(painter.shapes()[1].across == f32vec2{2.0f, 0.0f});

        // An upright line is as long, and twice as wide.
        CHECK(painter.shapes()[2].middle == f32vec2{100.0f, 5.0f});
        CHECK(glm::length(painter.shapes()[2].across) == 1.0f);
        CHECK(glm::length(painter.shapes()[2].up) == 2.0f);
    }
}
