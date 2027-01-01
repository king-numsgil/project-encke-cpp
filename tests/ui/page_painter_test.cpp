#include "core/pch.hpp"

#include "platform/paths.hpp"
#include "ui/instruments/page_painter.hpp"
#include "ui/paint/font.hpp"
#include "ui/paint/painter.hpp"
#include "vulkan/bindless.hpp"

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

        constexpr u32 kWhite = 0xffff'ffff;

        // Of a kind between two places, and the rest as .NET leaves it.
        DrawCommand command_of(DrawKind kind, f32 x0, f32 y0, f32 x1, f32 y1)
        {
            DrawCommand command{};
            command.kind      = kind;
            command.colour    = kWhite;
            command.colour_to = kWhite;
            command.x0        = x0;
            command.y0        = y0;
            command.x1        = x1;
            command.y1        = y1;
            return command;
        }

        struct Box
        {
            f32 left, top, right, bottom;
        };

        // What a page's commands come to.
        class Painter
        {
        public:
            Painter() { REQUIRE(fonts_.init(asset_directory() / "fonts" / "ProggyForever-Regular.ttf")); }

            void paint(Region const& region, span<DrawCommand const> commands, char const* text = "",
                       span<u32 const> images = {})
            {
                mods::wire::DisplayFrame const display{
                    .commands      = commands.data(),
                    .text          = text,
                    .command_count = static_cast<i32>(commands.size()),
                    .text_length   = static_cast<i32>(string_view{text}.size()),
                    .back          = 0,
                    .lit           = true,
                };
                painter.clear();
                paint_page(painter, region, display, images);
                REQUIRE_FALSE(painter.shapes().empty());
            }

            // The extent of what one command draws, by the corners of its shapes.
            // Nullopt if it drew nothing but the page's empty ground.
            optional<Box> extent(Region const& region, DrawCommand const& command, char const* text = "")
            {
                paint(region, {&command, 1}, text);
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
            paint::Fonts fonts_;

        public:
            paint::Painter painter{fonts_};
        };

        // Twice a page's units, away from the corner.
        constexpr Region kRegion{100, 200, 1024, 1024};
    }

    TEST_CASE("a page's shapes land in its region, at its resolution", "[instruments]")
    {
        Painter             painter;
        optional<Box> const box = painter.extent(kRegion, command_of(DrawKind::Rectangle, 10.0f, 20.0f, 30.0f, 50.0f));
        REQUIRE(box.has_value());
        CHECK(box->left == 120.0f);
        CHECK(box->top == 240.0f);
        CHECK(box->right == 160.0f);
        CHECK(box->bottom == 300.0f);

        // Square and of one colour, and on the colour the page was cleared to,
        // all over.
        CHECK(painter.painter.shapes()[1].numbers == f32vec4{0.0f});
        paint::Shape const& ground = painter.painter.shapes()[0];
        CHECK(ground.middle == f32vec2{612.0f, 712.0f});
        CHECK(ground.half == f32vec2{512.0f});
    }

    TEST_CASE("an outline stays inside its rectangle, and a line is where it says", "[instruments]")
    {
        Painter     painter;
        DrawCommand command         = command_of(DrawKind::Outline, 10.0f, 20.0f, 60.0f, 50.0f);
        command.size                = 4.0f;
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

    TEST_CASE("corners are as round as they can be and no rounder", "[instruments]")
    {
        Painter    painter;
        auto const radius = [&](DrawKind kind, f32 wanted) {
            DrawCommand command = command_of(kind, 0.0f, 0.0f, 100.0f, 40.0f);
            command.radius      = wanted;
            painter.paint(kRegion, {&command, 1});
            f32vec4 const& numbers = painter.painter.shapes()[1].numbers;
            return kind == DrawKind::Outline ? numbers.y : numbers.x;
        };
        for (DrawKind const kind : {DrawKind::Rectangle, DrawKind::Outline})
        {
            CHECK(radius(kind, 8.0f) == 16.0f);
            CHECK(radius(kind, 500.0f) == 40.0f);
            CHECK(radius(kind, -3.0f) == 0.0f);
        }
    }

    TEST_CASE("a gradient goes from corner to corner the way it is told", "[instruments]")
    {
        Painter     painter;
        DrawCommand command = command_of(DrawKind::Rectangle, 0.0f, 0.0f, 100.0f, 40.0f);
        command.colour_to   = 0xff00'0000;

        // How far along it is at a place from the middle, +Y up, as the shader has it.
        auto const part = [&](f32 angle, f32vec2 at) {
            command.from = angle;
            painter.paint(kRegion, {&command, 1});
            paint::Shape const& shape = painter.painter.shapes()[1];
            CHECK(shape.colour == kWhite);
            CHECK(shape.colour_to == 0xff00'0000);
            return 0.5f + glm::dot(at, f32vec2{shape.numbers.y, shape.numbers.z});
        };
        auto const close = [](f32 value) { return Catch::Approx(value).margin(1e-5); };
        CHECK(part(180.0f, {70.0f, 40.0f}) == close(0.0f));     // down, at the top
        CHECK(part(180.0f, {-70.0f, -40.0f}) == close(1.0f));
        CHECK(part(90.0f, {-100.0f, 13.0f}) == close(0.0f));    // to the right
        CHECK(part(90.0f, {100.0f, 13.0f}) == close(1.0f));
        CHECK(part(45.0f, {-100.0f, -40.0f}) == close(0.0f));   // and up as well
        CHECK(part(45.0f, {100.0f, 40.0f}) == close(1.0f));
        CHECK(part(45.0f, {0.0f, 0.0f}) == close(0.5f));
    }

    TEST_CASE("a picture is drawn once it is there", "[instruments]")
    {
        Painter            painter;
        array<u32, 2> const images{{77, BindlessSet::kInvalid}};
        DrawCommand         command = command_of(DrawKind::Image, 10.0f, 20.0f, 30.0f, 50.0f);
        auto const          drawn   = [&](i32 image) {
            command.image = image;
            painter.paint(kRegion, {&command, 1}, "", images);
            return painter.painter.shapes().size() == 2;
        };
        REQUIRE(drawn(0));
        CHECK(painter.painter.shapes()[1].kind == paint::Kind::Image);
        CHECK(painter.painter.shapes()[1].image == 77);
        CHECK_FALSE(drawn(1));
        CHECK_FALSE(drawn(2));
    }

    TEST_CASE("a clip holds for what follows it, and never reaches out of the display", "[instruments]")
    {
        Painter                     painter;
        DrawCommand const           box = command_of(DrawKind::Rectangle, 0.0f, 0.0f, 10.0f, 10.0f);
        array<DrawCommand, 7> const commands{{
            box,
            command_of(DrawKind::Clip, 10.2f, 20.0f, 30.0f, 50.0f),
            box,
            command_of(DrawKind::Clip, 0.0f, 0.0f, 0.0f, 0.0f),
            box,
            command_of(DrawKind::Clip, 0.0f, 0.0f, 1e6f, 1e6f),
            box,
        }};
        painter.paint(kRegion, commands);
        span<paint::Batch const> const batches = painter.painter.batches();
        REQUIRE(batches.size() == 4);
        CHECK(batches[0].count == 2);
        CHECK(batches[1].clip == Region{120, 240, 40, 60});
        CHECK(batches[1].count == 1);
        CHECK(batches[2].clip.width == 0);
        CHECK(batches[3].clip == kRegion);
        CHECK(batches[3].first == 4);
    }

    TEST_CASE("an arc runs clockwise from straight up", "[instruments]")
    {
        Painter     painter;
        DrawCommand command = command_of(DrawKind::Arc, 256.0f, 256.0f, 100.0f, 0.0f);
        command.size        = 2.0f;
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
        char const* text           = "xIGNOREDHH";
        DrawCommand command        = command_of(DrawKind::Text, 256.0f, 100.0f, 0.0f, 0.0f);
        command.size               = 40.0f;
        command.text_start         = 8;
        command.text_length        = 2;
        optional<Box> const left   = painter.extent(kRegion, command, text);
        command.align              = TextAlign::Centre;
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
                DrawCommand command = command_of(kind, 10.0f, 10.0f, bad, 20.0f);
                command.size        = 2.0f;
                command.to          = 90.0f;
                CHECK_FALSE(painter.extent(kRegion, command).has_value());
            }
            DrawCommand round = command_of(DrawKind::Rectangle, 10.0f, 10.0f, 20.0f, 20.0f);
            round.radius      = bad;
            CHECK_FALSE(painter.extent(kRegion, round).has_value());
        }
    }
}
