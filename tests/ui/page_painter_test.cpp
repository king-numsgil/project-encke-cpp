#include "core/pch.hpp"

#include "platform/paths.hpp"
#include "ui/instruments/page_painter.hpp"
#include "ui/paint/font.hpp"
#include "ui/paint/painter.hpp"

#include <limits>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace encke::instruments
{
    namespace
    {
        using mods::wire::DrawCommand;
        using mods::wire::DrawKind;
        using mods::wire::TextAlign;

        struct Box
        {
            f32 left, top, right, bottom;
        };

        // The extent of what one command draws, by the corners of its shapes.
        class Painter
        {
        public:
            Painter() { REQUIRE(font_.init(asset_directory() / "fonts" / "ProggyForever-Regular.ttf")); }

            // Nullopt if it drew nothing but the page's empty ground.
            optional<Box> extent(Region const& region, DrawCommand const& command, char const* text = "")
            {
                mods::wire::DisplayFrame const display{
                    .commands      = &command,
                    .text          = text,
                    .command_count = 1,
                    .text_length   = static_cast<i32>(string_view{text}.size()),
                    .back          = 0,
                    .lit           = true,
                };
                painter.clear();
                paint_page(painter, region, display);
                REQUIRE_FALSE(painter.shapes().empty());
                REQUIRE(painter.batches().size() == 1);
                CHECK(painter.batches()[0].clip == region);
                CHECK(painter.batches()[0].count == painter.shapes().size());
                if (painter.shapes().size() == 1)
                {
                    return nullopt;
                }
                Box box{1e9f, 1e9f, -1e9f, -1e9f};
                for (paint::Shape const& shape : painter.shapes().subspan(1))
                {
                    f32vec2 const reach = glm::abs(shape.across) * shape.half.x + glm::abs(shape.up) * shape.half.y;
                    box.left            = std::min(box.left, shape.middle.x - reach.x);
                    box.top             = std::min(box.top, shape.middle.y - reach.y);
                    box.right           = std::max(box.right, shape.middle.x + reach.x);
                    box.bottom          = std::max(box.bottom, shape.middle.y + reach.y);
                }
                return box;
            }

        private:
            paint::Font font_;

        public:
            paint::Painter painter{font_};
        };

        constexpr u32 kWhite = 0xffff'ffff;

        // Twice a page's units, away from the corner.
        constexpr Region kRegion{100, 200, 1024, 1024};
    }

    TEST_CASE("a page's shapes land in its region, at its resolution", "[instruments]")
    {
        Painter             painter;
        optional<Box> const box = painter.extent(
            kRegion, DrawCommand{.kind = DrawKind::Rectangle, .colour = kWhite, .x0 = 10.0f, .y0 = 20.0f,
                                 .x1 = 30.0f, .y1 = 50.0f, .size = 0.0f, .from = 0.0f, .to = 0.0f,
                                 .align = TextAlign::Left, .text_start = 0, .text_length = 0});
        REQUIRE(box.has_value());
        CHECK(box->left == 120.0f);
        CHECK(box->top == 240.0f);
        CHECK(box->right == 160.0f);
        CHECK(box->bottom == 300.0f);

        // On the colour the page was cleared to, all over.
        paint::Shape const& ground = painter.painter.shapes()[0];
        CHECK(ground.middle == f32vec2{612.0f, 712.0f});
        CHECK(ground.half == f32vec2{512.0f});
    }

    TEST_CASE("an outline stays inside its rectangle, and a line is where it says", "[instruments]")
    {
        Painter     painter;
        DrawCommand command{.kind = DrawKind::Outline, .colour = kWhite, .x0 = 10.0f, .y0 = 20.0f, .x1 = 60.0f,
                            .y1 = 50.0f, .size = 4.0f, .from = 0.0f, .to = 0.0f, .align = TextAlign::Left,
                            .text_start = 0, .text_length = 0};
        optional<Box> const outline = painter.extent(kRegion, command);
        REQUIRE(outline.has_value());
        CHECK(outline->left == 120.0f);
        CHECK(outline->bottom == 300.0f);
        CHECK(painter.painter.shapes()[1].numbers.x == 8.0f);

        command.kind             = DrawKind::Line;
        command.y1               = 20.0f;
        optional<Box> const line = painter.extent(kRegion, command);
        REQUIRE(line.has_value());
        CHECK(line->left == 120.0f);
        CHECK(line->right == 220.0f);
        CHECK(line->top == 236.0f);
        CHECK(line->bottom == 244.0f);
    }

    TEST_CASE("an arc runs clockwise from straight up", "[instruments]")
    {
        Painter     painter;
        DrawCommand command{.kind = DrawKind::Arc, .colour = kWhite, .x0 = 256.0f, .y0 = 256.0f, .x1 = 100.0f,
                            .y1 = 0.0f, .size = 2.0f, .from = 0.0f, .to = 90.0f, .align = TextAlign::Left,
                            .text_start = 0, .text_length = 0};
        for (auto const& [from, to] : {std::pair{0.0f, 90.0f}, std::pair{90.0f, 0.0f}})
        {
            command.from = from;
            command.to   = to;
            REQUIRE(painter.extent(kRegion, command).has_value());
            paint::Shape const& shape = painter.painter.shapes()[1];
            CHECK(shape.kind == paint::Kind::Arc);
            CHECK(shape.middle == f32vec2{612.0f, 712.0f});
            CHECK(shape.numbers.x == 198.0f);
            CHECK(shape.numbers.y == 202.0f);

            // Its middle is up and to the right, which is half of it to either side.
            CHECK(glm::length(shape.up - f32vec2{std::sqrt(0.5f), -std::sqrt(0.5f)}) < 1e-5f);
            CHECK(glm::length(shape.across - f32vec2{std::sqrt(0.5f), std::sqrt(0.5f)}) < 1e-5f);
            CHECK(shape.numbers.z == Catch::Approx(std::sqrt(0.5f)));
            CHECK(shape.numbers.w == Catch::Approx(std::sqrt(0.5f)));
        }

        // Round and round is round, and nowhere is nothing.
        command.to = 800.0f;
        REQUIRE(painter.extent(kRegion, command).has_value());
        CHECK(painter.painter.shapes()[1].kind == paint::Kind::Ring);
        command.to = command.from;
        CHECK_FALSE(painter.extent(kRegion, command).has_value());
    }

    TEST_CASE("text is put by its left, its middle or its right", "[instruments]")
    {
        Painter     painter;
        char const* text = "xIGNOREDHH";
        DrawCommand command{.kind = DrawKind::Text, .colour = kWhite, .x0 = 256.0f, .y0 = 100.0f, .x1 = 0.0f,
                            .y1 = 0.0f, .size = 40.0f, .from = 0.0f, .to = 0.0f, .align = TextAlign::Left,
                            .text_start = 8, .text_length = 2};
        optional<Box> const left = painter.extent(kRegion, command, text);
        command.align            = TextAlign::Centre;
        optional<Box> const centre = painter.extent(kRegion, command, text);
        command.align              = TextAlign::Right;
        optional<Box> const right  = painter.extent(kRegion, command, text);
        REQUIRE((left.has_value() && centre.has_value() && right.has_value()));

        f32 const at = 100.0f + 2.0f * 256.0f;
        CHECK(left->left >= at);
        CHECK(right->right <= at);
        CHECK(0.5f * (centre->left + centre->right) == Catch::Approx(at).margin(3.0f));
        // Two characters of a font 80 texels high, not ten, and inside its line.
        CHECK(left->right - left->left < 120.0f);
        CHECK(left->top >= 400.0f);
        CHECK(left->bottom <= 480.0f);
    }

    TEST_CASE("a command with a number that is not finite is left out", "[instruments]")
    {
        Painter painter;
        for (f32 const bad : {std::numeric_limits<f32>::quiet_NaN(), std::numeric_limits<f32>::infinity()})
        {
            for (DrawKind const kind : {DrawKind::Line, DrawKind::Rectangle, DrawKind::Outline, DrawKind::Arc})
            {
                CHECK_FALSE(painter
                                .extent(kRegion, DrawCommand{.kind = kind, .colour = kWhite, .x0 = 10.0f, .y0 = 10.0f,
                                                             .x1 = bad, .y1 = 20.0f, .size = 2.0f, .from = 0.0f,
                                                             .to = 90.0f, .align = TextAlign::Left,
                                                             .text_start = 0, .text_length = 0})
                                .has_value());
            }
        }
    }
}
