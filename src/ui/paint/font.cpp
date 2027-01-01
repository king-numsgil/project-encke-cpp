#include "core/pch.hpp"

#include "ui/paint/font.hpp"

#include "core/log.hpp"

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <algorithm>
#include <cmath>

namespace encke::paint
{
    namespace
    {
        // What the font is measured at, large enough that SDL_ttf's whole
        // numbers are as good as the font's own. At an eighth of this, letters 32
        // high were a texel further apart than they should be: 17.49 came out
        // over a half.
        constexpr f32 kMeasured = 16384.0f;

        // ProggyForever is drawn this much larger than its line, and lower by
        // this much of it, or its tails ride high. ImGui, which the displays were
        // drawn with first, has the same.
        constexpr f32 kLarger = 1.015f;
        constexpr f32 kLower  = 1.0f / 32.0f;

        // Clear texels between letters.
        constexpr u32 kGap = 1;

        u64 key(u32 character, u32 height)
        {
            return (static_cast<u64>(height) << 32) | character;
        }
    }

    u32 take_character(string_view& text)
    {
        char const* at   = text.data();
        size_t      left = text.size();
        u32 const   character = SDL_StepUTF8(&at, &left);

        // A zero in the text is a character to us, and the end to SDL.
        text.remove_prefix(std::max<size_t>(text.size() - left, 1));
        return character;
    }

    Font::~Font()
    {
        shutdown();
    }

    bool Font::init(std::filesystem::path const& file)
    {
        started_ = TTF_Init();
        if (!started_)
        {
            log::error("fonts: SDL_ttf would not start: %s", SDL_GetError());
            return false;
        }
        std::u8string const path = file.u8string();
        font_ = TTF_OpenFont(reinterpret_cast<char const*>(path.c_str()), kMeasured);
        if (font_ == nullptr)
        {
            log::error("fonts: %s", SDL_GetError());
            shutdown();
            return false;
        }

        // Fitted to the texels, a letter would be another shape at every height.
        TTF_SetFontHinting(font_, TTF_HINTING_NONE);
        f32 const up   = static_cast<f32>(TTF_GetFontAscent(font_));
        f32 const down = static_cast<f32>(-TTF_GetFontDescent(font_));
        if (!(up + down > 0.0f))
        {
            log::error("fonts: %s has no height", reinterpret_cast<char const*>(path.c_str()));
            shutdown();
            return false;
        }
        size_     = kLarger * kMeasured / (up + down);
        baseline_ = up / (up + down);
        image_.assign(size_t{kImageSize} * kImageSize, 0);
        changed_ = Area{0, 0, kImageSize, kImageSize};
        return true;
    }

    void Font::shutdown()
    {
        if (font_ != nullptr)
        {
            TTF_CloseFont(font_);
            font_ = nullptr;
        }
        if (started_)
        {
            TTF_Quit();
            started_ = false;
        }
        letters_.clear();
        steps_.clear();
        image_.clear();
        shelf_x_      = 0;
        shelf_y_      = 0;
        shelf_height_ = 0;
        full_         = false;
        changed_      = {};
    }

    Font::Letter const& Font::letter(u32 character, f32 height)
    {
        u32 const  rounded = static_cast<u32>(std::max(std::lround(height), 1L));
        auto const found   = letters_.find(key(character, rounded));
        if (found != letters_.end())
        {
            return found->second;
        }
        return letters_.emplace(key(character, rounded), make(character, rounded)).first->second;
    }

    f32 Font::width(string_view text, f32 height)
    {
        i32 across = 0;
        each_character(text, [&](u32 character) { across += letter(character, height).step; });
        return static_cast<f32>(across);
    }

    Font::Area Font::take_changed()
    {
        return std::exchange(changed_, {});
    }

    Font::Letter Font::make(u32 character, u32 height)
    {
        Letter letter;
        if (font_ == nullptr)
        {
            return letter;
        }
        if (!TTF_FontHasGlyph(font_, character))
        {
            character = '?';
        }
        f32 const size = size_ * static_cast<f32>(height);

        // Its step, from the large size, where rounding takes nothing away.
        auto measured = steps_.find(character);
        if (measured == steps_.end())
        {
            int step = 0;
            TTF_SetFontSize(font_, kMeasured);
            TTF_GetGlyphMetrics(font_, character, nullptr, nullptr, nullptr, nullptr, &step);
            measured = steps_.emplace(character, static_cast<f32>(step) / kMeasured).first;
        }
        letter.step = static_cast<i32>(std::lround(measured->second * size));

        int left = 0;
        int top  = 0;
        TTF_SetFontSize(font_, size);
        if (!TTF_GetGlyphMetrics(font_, character, &left, nullptr, nullptr, &top, nullptr))
        {
            return letter;
        }
        f32 const line     = static_cast<f32>(height);
        i32 const baseline = static_cast<i32>(std::ceil(baseline_ * line) + std::floor(kLower * line + 0.5f));
        letter.left        = left;
        letter.top         = baseline - top;

        SDL_Surface* const drawn = TTF_GetGlyphImage(font_, character, nullptr);
        if (drawn == nullptr)
        {
            return letter;   // a space
        }
        SDL_Surface* const surface = SDL_ConvertSurface(drawn, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(drawn);
        if (surface == nullptr)
        {
            log::error("fonts: %s", SDL_GetError());
            return letter;
        }
        u32 const  width    = static_cast<u32>(surface->w);
        u32 const  rows     = static_cast<u32>(surface->h);
        auto const coverage = [&](u32 column, u32 row) {
            return static_cast<u8 const*>(
                surface->pixels)[size_t{row} * static_cast<size_t>(surface->pitch) + size_t{column} * 4 + 3];
        };

        // A space has an image too, with nothing in it.
        bool anything = false;
        for (u32 row = 0; row < rows && !anything; ++row)
        {
            for (u32 column = 0; column < width && !anything; ++column)
            {
                anything = coverage(column, row) != 0;
            }
        }
        letter.width  = anything ? width : 0;
        letter.height = anything ? rows : 0;
        if (anything && place(letter))
        {
            for (u32 row = 0; row < rows; ++row)
            {
                u8* const to = image_.data() + size_t{letter.y + row} * kImageSize + letter.x;
                for (u32 column = 0; column < width; ++column)
                {
                    to[column] = coverage(column, row);
                }
            }
        }
        SDL_DestroySurface(surface);
        return letter;
    }

    bool Font::place(Letter& letter)
    {
        // In rows, as letters come, each as high as its highest. Those of one
        // height mostly come together.
        if (shelf_x_ + letter.width > kImageSize)
        {
            shelf_y_ += shelf_height_ + kGap;
            shelf_x_      = 0;
            shelf_height_ = 0;
        }
        if (letter.width > kImageSize || shelf_y_ + letter.height > kImageSize)
        {
            if (!full_)
            {
                log::error("fonts: no room left for letters; fewer heights of text, or smaller ones, would fit");
                full_ = true;
            }
            letter.width  = 0;
            letter.height = 0;
            return false;
        }
        letter.x = shelf_x_;
        letter.y = shelf_y_;
        shelf_x_ += letter.width + kGap;
        shelf_height_ = std::max(shelf_height_, letter.height);

        if (changed_.width == 0)
        {
            changed_ = Area{letter.x, letter.y, letter.width, letter.height};
            return true;
        }
        u32 const right  = std::max(changed_.x + changed_.width, letter.x + letter.width);
        u32 const bottom = std::max(changed_.y + changed_.height, letter.y + letter.height);
        changed_.x       = std::min(changed_.x, letter.x);
        changed_.y       = std::min(changed_.y, letter.y);
        changed_.width   = right - changed_.x;
        changed_.height  = bottom - changed_.y;
        return true;
    }
}
