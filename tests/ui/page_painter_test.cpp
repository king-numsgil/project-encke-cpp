#include "core/pch.hpp"

#include "ui/instruments/page_painter.hpp"

#include <limits>

#include <imgui.h>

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

        // An ImGui with no renderer, which is all that drawing into a list
        // wants, and the extent of what one command draws, less the
        // half texel ImGui fades an edge over.
        class Painter
        {
        public:
            Painter() : context_{ImGui::CreateContext()}
            {
                ImGui::SetCurrentContext(context_);
                ImGuiIO& io     = ImGui::GetIO();
                io.IniFilename  = nullptr;
                io.DisplaySize  = ImVec2{2048.0f, 2048.0f};
                io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
                io.Fonts->AddFontDefaultVector();
                ImGui::NewFrame();
            }
            ~Painter()
            {
                ImGui::EndFrame();
                ImGui::DestroyContext(context_);
            }
            Painter(Painter const&)            = delete;
            Painter& operator=(Painter const&) = delete;

            // Nullopt if it drew nothing.
            optional<Box> extent(Region const& region, DrawCommand const& command, char const* text = "")
            {
                ImDrawList&      list = *ImGui::GetForegroundDrawList();
                ImGui::PushFont(nullptr, 20.0f);
                list._ResetForNewFrame();
                list.PushTexture(ImGui::GetIO().Fonts->TexRef);
                list.PushClipRectFullScreen();
                mods::wire::DisplayFrame const display{
                    .commands      = &command,
                    .text          = text,
                    .command_count = 1,
                    .text_length   = static_cast<i32>(string_view{text}.size()),
                    .back          = 0,
                    .lit           = true,
                };
                paint_page(list, region, display);
                ImGui::PopFont();
                if (list.VtxBuffer.empty())
                {
                    return nullopt;
                }
                Box box{1e9f, 1e9f, -1e9f, -1e9f};
                for (ImDrawVert const& vertex : list.VtxBuffer)
                {
                    box.left   = std::min(box.left, vertex.pos.x);
                    box.top    = std::min(box.top, vertex.pos.y);
                    box.right  = std::max(box.right, vertex.pos.x);
                    box.bottom = std::max(box.bottom, vertex.pos.y);
                }
                return box;
            }

        private:
            ImGuiContext* context_;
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
    }

    TEST_CASE("an outline stays inside its rectangle, and a line is where it says", "[instruments]")
    {
        Painter     painter;
        DrawCommand command{.kind = DrawKind::Outline, .colour = kWhite, .x0 = 10.0f, .y0 = 20.0f, .x1 = 60.0f,
                            .y1 = 50.0f, .size = 4.0f, .from = 0.0f, .to = 0.0f, .align = TextAlign::Left,
                            .text_start = 0, .text_length = 0};
        optional<Box> const outline = painter.extent(kRegion, command);
        REQUIRE(outline.has_value());
        CHECK(outline->left == Catch::Approx(120.0f).margin(1.0f));
        CHECK(outline->bottom == Catch::Approx(300.0f).margin(1.0f));

        command.kind              = DrawKind::Line;
        command.y1                = 20.0f;
        optional<Box> const line = painter.extent(kRegion, command);
        REQUIRE(line.has_value());
        CHECK(0.5f * (line->top + line->bottom) == Catch::Approx(240.0f).margin(0.01f));
        CHECK(line->bottom - line->top == Catch::Approx(8.0f).margin(2.0f));
    }

    TEST_CASE("an arc runs clockwise from straight up", "[instruments]")
    {
        Painter             painter;
        // From up to the right: the top right quarter alone.
        optional<Box> const box = painter.extent(
            kRegion, DrawCommand{.kind = DrawKind::Arc, .colour = kWhite, .x0 = 256.0f, .y0 = 256.0f,
                                 .x1 = 100.0f, .y1 = 0.0f, .size = 2.0f, .from = 0.0f, .to = 90.0f,
                                 .align = TextAlign::Left, .text_start = 0, .text_length = 0});
        REQUIRE(box.has_value());
        CHECK(box->left == Catch::Approx(612.0f).margin(3.0f));
        CHECK(box->right == Catch::Approx(812.0f).margin(4.0f));
        CHECK(box->top == Catch::Approx(512.0f).margin(4.0f));
        CHECK(box->bottom == Catch::Approx(712.0f).margin(3.0f));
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
        // Two characters of a font 80 texels high, not ten.
        CHECK(left->right - left->left < 120.0f);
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
