#include "core/pch.hpp"

#include "ui/paint/painter.hpp"

#include "ui/paint/font.hpp"

#include <algorithm>
#include <cmath>

namespace encke::paint
{
    namespace
    {
        // What a corner can have of a radius, in a rectangle `half` to each side.
        f32 fitting(f32 radius, f32vec2 const& half)
        {
            return std::clamp(radius, 0.0f, std::min(half.x, half.y));
        }
    }

    void Painter::clear()
    {
        shapes_.clear();
        batches_.clear();
    }

    void Painter::clip(instruments::Region const& region)
    {
        batches_.push_back(Batch{.clip = region, .first = static_cast<u32>(shapes_.size()), .count = 0});
    }

    void Painter::add(Shape const& shape)
    {
        if (batches_.empty())
        {
            clip(instruments::Region{0, 0, instruments::kAtlasWidth, instruments::kAtlasHeight});
        }
        shapes_.push_back(shape);
        ++batches_.back().count;
    }

    void Painter::box(f32vec2 const& from, f32vec2 const& to, u32 colour, f32 radius)
    {
        f32vec2 const half = 0.5f * glm::abs(to - from);
        add(Shape{.middle  = 0.5f * (from + to),
                  .half    = half,
                  .numbers = f32vec4{fitting(radius, half), 0.0f, 0.0f, 0.0f},
                  .colour  = colour,
                  .kind    = Kind::Box});
    }

    void Painter::gradient(f32vec2 const& from, f32vec2 const& to, u32 colour, u32 colour_to, f32 angle, f32 radius)
    {
        f32vec2 const half = 0.5f * glm::abs(to - from);
        f32vec2 const way{std::sin(glm::radians(angle)), std::cos(glm::radians(angle))};

        // From the middle to the corner furthest along, which is half of it.
        f32 const reach = glm::dot(glm::abs(way), half);
        if (!(reach > 0.0f))
        {
            return;
        }
        add(Shape{.middle    = 0.5f * (from + to),
                  .half      = half,
                  .numbers   = f32vec4{fitting(radius, half), way * (0.5f / reach), 0.0f},
                  .colour    = colour,
                  .kind      = Kind::Box,
                  .colour_to = colour_to});
    }

    void Painter::outline(f32vec2 const& from, f32vec2 const& to, f32 line, u32 colour, f32 radius)
    {
        f32vec2 const half = 0.5f * glm::abs(to - from);
        add(Shape{.middle  = 0.5f * (from + to),
                  .half    = half,
                  .numbers = f32vec4{line, fitting(radius, half), 0.0f, 0.0f},
                  .colour  = colour,
                  .kind    = Kind::Outline});
    }

    void Painter::image(f32vec2 const& from, f32vec2 const& to, u32 texture, u32 colour, f32 radius)
    {
        f32vec2 const half = 0.5f * glm::abs(to - from);
        if (!(half.x > 0.0f) || !(half.y > 0.0f))
        {
            return;
        }
        add(Shape{.middle  = 0.5f * (from + to),
                  .half    = half,
                  .numbers = f32vec4{fitting(radius, half), 0.0f, 0.0f, 0.0f},
                  .colour  = colour,
                  .kind    = Kind::Image,
                  .image   = texture});
    }

    void Painter::line(f32vec2 const& from, f32vec2 const& to, f32 width, u32 colour)
    {
        f32vec2 const way    = to - from;
        f32 const     length = glm::length(way);
        if (!(length > 0.0f))
        {
            return;
        }
        f32vec2 const across = way / length;
        add(Shape{.middle  = 0.5f * (from + to),
                  .across  = across,
                  .up      = f32vec2{across.y, -across.x},
                  .half    = 0.5f * f32vec2{length, width},
                  .numbers = f32vec4{0.0f},
                  .colour  = colour,
                  .kind    = Kind::Box});
    }

    void Painter::arc(f32vec2 const& middle, f32 radius, f32 from, f32 to, f32 width, u32 colour)
    {
        // Once round is all there is.
        f32 const turn  = std::clamp(to - from, -360.0f, 360.0f);
        f32 const inner = radius - 0.5f * width;
        f32 const outer = radius + 0.5f * width;
        if (turn == 0.0f || !(outer > 0.0f))
        {
            return;
        }
        // Its own up is half way along it.
        f32 const half  = glm::radians(0.5f * std::abs(turn));
        f32 const way   = glm::radians(from + 0.5f * turn);
        bool const whole = std::abs(turn) >= 360.0f;
        add(Shape{.middle  = middle,
                  .across  = whole ? f32vec2{1.0f, 0.0f} : f32vec2{std::cos(way), std::sin(way)},
                  .up      = whole ? f32vec2{0.0f, -1.0f} : f32vec2{std::sin(way), -std::cos(way)},
                  .half    = f32vec2{outer},
                  .numbers = f32vec4{inner, outer, std::sin(half), std::cos(half)},
                  .colour  = colour,
                  .kind    = whole ? Kind::Ring : Kind::Arc});
    }

    void Painter::arrow(f32vec2 const& foot, f32vec2 const& tip, f32 half, u32 colour)
    {
        f32vec2 const way    = tip - foot;
        f32 const     length = glm::length(way);
        if (!(length > 0.0f) || !(half > 0.0f))
        {
            return;
        }
        f32vec2 const up = way / length;
        add(Shape{.middle  = 0.5f * (foot + tip),
                  .across  = f32vec2{-up.y, up.x},
                  .up      = up,
                  .half    = f32vec2{half, 0.5f * length},
                  .numbers = f32vec4{0.0f},
                  .colour  = colour,
                  .kind    = Kind::Arrow});
    }

    void Painter::text(f32vec2 const& at, f32 height, u32 colour, string_view text, u32 font)
    {
        if (fonts_ == nullptr)
        {
            return;
        }
        f32vec2 pen = glm::trunc(at);
        each_character(text, [&](u32 character) {
            Fonts::Letter const& letter = fonts_->letter(character, height, font);
            if (letter.width != 0)
            {
                f32vec2 const half = 0.5f * f32vec2{static_cast<f32>(letter.width), static_cast<f32>(letter.height)};
                add(Shape{.middle  = pen + f32vec2{static_cast<f32>(letter.left), static_cast<f32>(letter.top)} + half,
                          .half    = half,
                          .numbers = f32vec4{static_cast<f32>(letter.x), static_cast<f32>(letter.y), 0.0f, 0.0f},
                          .colour  = colour,
                          .kind    = Kind::Letter});
            }
            pen.x += static_cast<f32>(letter.step);
        });
    }

    f32 Painter::text_width(f32 height, string_view text, u32 font) const
    {
        return fonts_ == nullptr ? 0.0f : fonts_->width(text, height, font);
    }
}
