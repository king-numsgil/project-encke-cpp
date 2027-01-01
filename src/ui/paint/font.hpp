#pragma once

#include <filesystem>
#include <unordered_map>
#include <utility>

struct TTF_Font;

namespace encke::paint
{
    // The letters of some fonts as coverage, in one image that they are drawn
    // from, each at each height it is wanted in and put there when first asked
    // for. SDL_ttf makes them. Nothing here needs a GPU: what changed in the
    // image since it was last uploaded is in `changed`.
    //
    // A text's height is its line's, from the top of the tallest letter to the
    // bottom of the lowest, and a letter's step is a whole number of texels, so
    // that every letter lies on texels and is as sharp as it can be.
    class Fonts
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

        // How a font's letters are fitted to their line, for one whose own
        // measures look wrong: this much larger, and lower by this much of it.
        struct Fit
        {
            f32 larger = 1.0f;
            f32 lower  = 0.0f;
        };

        Fonts() = default;
        ~Fonts();

        Fonts(Fonts const&)            = delete;
        Fonts& operator=(Fonts const&) = delete;
        Fonts(Fonts&&)                 = delete;
        Fonts& operator=(Fonts&&)      = delete;

        // With the font that is number 0, ProggyForever, which the displays write
        // in unless told otherwise. False, with a line in the log, without it.
        bool init(std::filesystem::path const& first);
        void shutdown();

        // Another, by its number: the one it has already, for a file that was
        // added before. Nullopt, with a line in the log, if it does not open.
        optional<u32> add(std::filesystem::path const& file, Fit const& fit);

        // A character the font lacks is its question mark, and a font that is not
        // there has no letters. `height` is rounded.
        Letter const& letter(u32 character, f32 height, u32 font = 0);

        // A letter's step over the height of its line, before it is rounded.
        f32 step(u32 character, u32 font = 0);

        // How wide a line of UTF-8 is, texels.
        f32 width(string_view text, f32 height, u32 font = 0);

        // The image, a byte a texel, in rows of kImageSize, and the part of it
        // that is new since the last time this was asked.
        span<u8 const> image() const { return image_; }
        Area           take_changed();

    private:
        struct Face
        {
            std::filesystem::path file;
            TTF_Font*             font = nullptr;

            // Its own measures, per height of a line: what size it is set at, how
            // far down the baseline is, and how much further the fit has it.
            f32 size     = 0.0f;
            f32 baseline = 0.0f;
            f32 lower    = 0.0f;

            // Each character's step, as step().
            std::unordered_map<u32, f32> steps;
        };

        Letter make(Face& face, u32 character, u32 height);

        // Finds room in the image for a letter of its size. False once it is
        // full, and the letter is then empty.
        bool place(Letter& letter);

        bool         started_ = false;   // SDL_ttf, which counts its starts
        vector<Face> faces_;

        // By the font, the height, then the character.
        std::unordered_map<u64, Letter> letters_;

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
