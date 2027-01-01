#include "core/pch.hpp"

#include "mods/mod_host.hpp"
#include "platform/paths.hpp"
#include "ui/paint/font.hpp"
#include "ui/paint/painter.hpp"

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

namespace encke::paint
{
    namespace
    {
        std::filesystem::path const kFile = asset_directory() / "fonts" / "ProggyForever-Regular.ttf";

        // One of the game's, whose letters are not all as wide.
        std::filesystem::path other_file()
        {
            return mods::ModPaths::beside_executable().mods / "base" / "fonts" / "Sora-Regular.ttf";
        }

        u8 texel(Fonts const& fonts, Fonts::Letter const& letter, u32 x, u32 y)
        {
            return fonts.image()[size_t{letter.y + y} * Fonts::kImageSize + letter.x + x];
        }
    }

    TEST_CASE("letters are drawn once for each height, and lie within their line", "[font]")
    {
        Fonts fonts;
        REQUIRE(fonts.init(kFile));
        REQUIRE(fonts.add(other_file(), Fonts::Fit{}) == 1u);
        for (u32 const font : {0u, 1u})
        {
            for (f32 const height : {16.0f, 22.19f, 32.0f, 80.0f, 300.0f})
            {
                CAPTURE(font, height);
                Fonts::Letter const capital = fonts.letter('H', height, font);
                Fonts::Letter const tail    = fonts.letter('g', height, font);
                CHECK(capital.width > 0);
                CHECK(capital.left >= 0);
                CHECK(capital.top >= 0);
                // The lowest tails hang a little under it, by roundings.
                CHECK(static_cast<f32>(tail.top) + static_cast<f32>(tail.height) <= height * 1.05f + 2.0f);

                // They stand on one line, and the tail hangs under it.
                Fonts::Letter const other = fonts.letter('E', height, font);
                CHECK(capital.top + static_cast<i32>(capital.height) == other.top + static_cast<i32>(other.height));
                CHECK(tail.top + static_cast<i32>(tail.height) > capital.top + static_cast<i32>(capital.height));

                // Every letter of the first font is as wide.
                CHECK((fonts.width("iii", height, font) == fonts.width("WWW", height, font)) == (font == 0));
                CHECK(fonts.width("HHH", height, font) == 3.0f * static_cast<f32>(capital.step));

                // A step is what step() says, rounded, which C# goes by.
                CHECK(capital.step == std::lround(fonts.step('H', font) * std::round(height)));

                // Something is in it, black and white, and the next asking finds it there.
                u8 most = 0;
                for (u32 y = 0; y < capital.height; ++y)
                {
                    for (u32 x = 0; x < capital.width; ++x)
                    {
                        most = std::max(most, texel(fonts, capital, x, y));
                    }
                }
                CHECK(most > 200);
                Fonts::Letter const again = fonts.letter('H', height, font);
                CHECK(again.x == capital.x);
                CHECK(again.y == capital.y);
            }
        }
    }

    TEST_CASE("letters are as far apart as the pages were laid out for", "[font]")
    {
        // What ImGui made of the same font, which drew the displays before. 32 is
        // within a hundredth of a texel of the next. From 128 on ImGui no longer
        // keeps to whole texels.
        Fonts fonts;
        REQUIRE(fonts.init(kFile));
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
            CHECK(static_cast<f32>(fonts.letter('0', height).step) ==
                  ImGui::GetFont()->GetFontBaked(height)->GetCharAdvance('0'));
        }
        ImGui::EndFrame();
        ImGui::DestroyContext(context);
    }

    TEST_CASE("what is new in the fonts' image is told once", "[font]")
    {
        Fonts fonts;
        REQUIRE(fonts.init(kFile));
        Fonts::Area const all = fonts.take_changed();
        CHECK(all.width == Fonts::kImageSize);
        CHECK(all.height == Fonts::kImageSize);
        CHECK(fonts.take_changed().width == 0);

        Fonts::Letter const a    = fonts.letter('a', 32.0f);
        Fonts::Letter const b    = fonts.letter('b', 48.0f);
        Fonts::Area const   both = fonts.take_changed();
        CHECK(both.x == a.x);
        CHECK(both.x + both.width == b.x + b.width);
        CHECK(both.height == std::max(a.height, b.height));
        fonts.letter('a', 32.0f);
        CHECK(fonts.take_changed().width == 0);

        // A space is nothing to draw, and still takes its room.
        Fonts::Letter const space = fonts.letter(' ', 32.0f);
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
        Fonts fonts;
        REQUIRE(fonts.init(kFile));
        CHECK(fonts.letter(0x1f680, 32.0f).width == fonts.letter('?', 32.0f).width);
        CHECK(fonts.step(0x1f680) == fonts.step('?'));
    }

    TEST_CASE("a full image leaves letters out and nothing else", "[font]")
    {
        Fonts fonts;
        REQUIRE(fonts.init(kFile));
        u32 left_out = 0;
        for (f32 height = 512.0f; height > 490.0f; height -= 1.0f)
        {
            for (u32 character = 'A'; character <= 'Z'; ++character)
            {
                Fonts::Letter const letter = fonts.letter(character, height);
                REQUIRE(letter.x + letter.width <= Fonts::kImageSize);
                REQUIRE(letter.y + letter.height <= Fonts::kImageSize);
                CHECK(letter.step > 0);
                left_out += letter.width == 0 ? 1 : 0;
            }
        }
        CHECK(left_out > 0);
    }

    TEST_CASE("no font is an error and not a crash", "[font]")
    {
        Fonts fonts;
        CHECK_FALSE(fonts.init(asset_directory() / "fonts" / "nowhere.ttf"));
        CHECK(fonts.letter('a', 32.0f).width == 0);
        CHECK(fonts.width("abc", 32.0f) == 0.0f);

        // Nor is one of several that does not open, or that nobody added.
        REQUIRE(fonts.init(kFile));
        CHECK_FALSE(fonts.add(asset_directory() / "input" / "default.json", Fonts::Fit{}).has_value());
        CHECK(fonts.width("abc", 32.0f, 1) == 0.0f);
        CHECK(fonts.step('a', 1) == 0.0f);

        // The same file is the same font.
        CHECK(fonts.add(other_file(), Fonts::Fit{}) == 1u);
        CHECK(fonts.add(other_file(), Fonts::Fit{}) == 1u);
    }

    TEST_CASE("what is stretched keeps its place about the middle", "[font]")
    {
        Painter painter;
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
