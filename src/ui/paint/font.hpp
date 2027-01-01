#pragma once

#include <filesystem>
#include <unordered_map>
#include <utility>

struct TTF_Font;

namespace encke::paint
{
    // A font's letters as coverage, in one image that they are drawn from, each
    // at each height it is wanted in and put there when first asked for. SDL_ttf
    // makes them. Nothing here needs a GPU: what changed in the image since it
    // was last uploaded is in `changed`.
    //
    // A text's height is its line's, from the top of the tallest letter to the
    // bottom of the lowest, and a letter's step is a whole number of texels, so
    // that every letter lies on texels and is as sharp as it can be.
    class Font
    {
    public:
        // Texels on a side.
        static constexpr u32 kImageSize = 2048;

        struct Letter
        {
            // In the image. Empty for a space.
            u32 x      = 0;
            u32 y      = 0;
            u32 width  = 0;
            u32 height = 0;

            // From the pen and the top of the line to its corner, texels.
            i32 left = 0;
            i32 top  = 0;

            i32 step = 0;   // to the next pen
        };

        struct Area
        {
            u32 x      = 0;
            u32 y      = 0;
            u32 width  = 0;
            u32 height = 0;
        };

        Font() = default;
        ~Font();

        Font(Font const&)            = delete;
        Font& operator=(Font const&) = delete;
        Font(Font&&)                 = delete;
        Font& operator=(Font&&)      = delete;

        // False, with a line in the log, if there is no such font.
        bool init(std::filesystem::path const& file);
        void shutdown();

        // A character the font lacks is its question mark. `height` is rounded.
        Letter const& letter(u32 character, f32 height);

        // How wide a line of UTF-8 is, texels.
        f32 width(string_view text, f32 height);

        // The image, a byte a texel, in rows of kImageSize, and the part of it
        // that is new since the last time this was asked.
        span<u8 const> image() const { return image_; }
        Area           take_changed();

    private:
        Letter make(u32 character, u32 height);

        // Finds room in the image for a letter of its size. False once it is
        // full, and the letter is then empty.
        bool place(Letter& letter);

        TTF_Font*  font_    = nullptr;
        bool       started_ = false;   // SDL_ttf, which counts its starts

        // The font's own measures, per height of a line: what size it is set
        // at, and how far down the baseline is.
        f32 size_     = 0.0f;
        f32 baseline_ = 0.0f;

        // By the height, then the character.
        std::unordered_map<u64, Letter> letters_;

        // Each character's step at the size it was measured at, over that size.
        std::unordered_map<u32, f32> steps_;

        vector<u8> image_;
        u32        shelf_x_      = 0;
        u32        shelf_y_      = 0;
        u32        shelf_height_ = 0;
        bool       full_         = false;

        Area changed_;
    };

    // The characters of some UTF-8, one after another.
    template<typename Visit>
    void each_character(string_view text, Visit const& visit);

    // Takes the first character off `text`, which is not empty.
    u32 take_character(string_view& text);

    template<typename Visit>
    void each_character(string_view text, Visit const& visit)
    {
        while (!text.empty())
        {
            visit(take_character(text));
        }
    }
}
