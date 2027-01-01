#pragma once

#include "render/instrument_atlas.hpp"

namespace encke::paint
{
    class Fonts;

    // sRGB, red in the lowest byte, as the wire has it.
    constexpr u32 rgba(u32 red, u32 green, u32 blue, u32 alpha = 255)
    {
        return red | (green << 8) | (blue << 16) | (alpha << 24);
    }

    // What shaders/paint.slang finds in a shape's rectangle.
    enum class Kind : u32
    {
        Box     = 0,   // all of it, with corners of the radius `numbers.x`; with a gradient, `numbers.yz` is the
                       // way from `colour` to `colour_to`, as long as its share of that is to a unit
        Outline = 1,   // its edge, `numbers.x` wide, inside it, with corners of the radius `numbers.y`
        Ring    = 2,   // between the radii `numbers.xy`
        Arc     = 3,   // the same, to either side of its own up by the angle whose sine and cosine `numbers.zw` are
        Arrow   = 4,   // a triangle, from its whole lower edge to the middle of the upper
        Letter  = 5,   // out of the font's image, from the texel `numbers.xy`
        Image   = 6,   // all of `image` over all of it, times `colour`, with corners of the radius `numbers.x`
    };

    // One instance, a rectangle that the shader draws something in. Its own
    // units are texels, unless it is stretched, with +Y up.
    struct Shape
    {
        f32vec2 middle{0.0f};          // texels of the target, +Y down
        f32vec2 across{1.0f, 0.0f};    // its own +X there
        f32vec2 up{0.0f, -1.0f};       // its own +Y there
        f32vec2 half{0.0f};            // from its middle to its sides, its own units
        f32vec4 numbers{0.0f};
        u32     colour    = 0;
        Kind    kind      = Kind::Box;
        u32     colour_to = 0;
        u32     image     = 0;   // bindless
    };
    static_assert(sizeof(Shape) == 64);

    // Shapes that one clip holds for.
    struct Batch
    {
        instruments::Region clip;
        u32                 first = 0;
        u32                 count = 0;
    };

    // Takes down shapes for PaintVulkan to draw, each over those before. Positions
    // are texels of the target, from its top left, +Y down, and angles degrees
    // clockwise from straight up. Every shape is smooth at its edges, and one
    // whose edges are on texels is sharp.
    class Painter
    {
    public:
        // One without fonts writes nothing.
        Painter() = default;
        explicit Painter(Fonts& fonts) : fonts_{&fonts} {}

        void clear();

        // What follows shows only in there.
        void clip(instruments::Region const& region);

        // Corners of a `radius` up to half the shorter side, or as round as
        // they can be.
        void box(f32vec2 const& from, f32vec2 const& to, u32 colour, f32 radius = 0.0f);

        // From one colour to another toward `angle`, edge to edge: the corners
        // furthest that way and the other have them whole.
        void gradient(f32vec2 const& from, f32vec2 const& to, u32 colour, u32 colour_to, f32 angle, f32 radius = 0.0f);

        // `line` wide, all of it inside. The radius is the outer edge's.
        void outline(f32vec2 const& from, f32vec2 const& to, f32 line, u32 colour, f32 radius = 0.0f);

        // A whole texture, by its bindless handle, its colours premultiplied
        // (premultiply_alpha).
        void image(f32vec2 const& from, f32vec2 const& to, u32 texture, u32 colour, f32 radius = 0.0f);

        void line(f32vec2 const& from, f32vec2 const& to, f32 width, u32 colour);

        // `radius` is to the middle of the line. One as thick as it is wide is
        // a disc, or a piece of one.
        void arc(f32vec2 const& middle, f32 radius, f32 from, f32 to, f32 width, u32 colour);

        // A triangle from the middle of its foot to its tip, `half` to each side.
        void arrow(f32vec2 const& foot, f32vec2 const& tip, f32 half, u32 colour);

        // One line of UTF-8, `height` high, its top left at the texel `at` is in.
        // `font` is its number among the fonts.
        void text(f32vec2 const& at, f32 height, u32 colour, string_view text, u32 font = 0);
        f32  text_width(f32 height, string_view text, u32 font = 0) const;

        // What `draw` draws, `by` times as wide about the column `x`.
        template<typename Draw>
        void stretched(f32 x, f32 by, Draw const& draw)
        {
            size_t const first = shapes_.size();
            draw();
            for (size_t index = first; index < shapes_.size(); ++index)
            {
                Shape& shape   = shapes_[index];
                shape.middle.x = x + (shape.middle.x - x) * by;
                shape.across.x *= by;
                shape.up.x *= by;
            }
        }

        span<Shape const> shapes() const { return shapes_; }
        span<Batch const> batches() const { return batches_; }

    private:
        void add(Shape const& shape);

        Fonts*        fonts_ = nullptr;
        vector<Shape> shapes_;
        vector<Batch> batches_;
    };
}
