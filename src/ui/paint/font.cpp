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
        // What a font is measured at, large enough that SDL_ttf's whole
        // numbers are as good as the font's own. At an eighth of this, letters 32
        // high were a texel further apart than they should be: 17.49 came out
        // over a half.
        constexpr f32 kMeasured = 16384.0f;

        // ProggyForever's tails ride high without this. ImGui, which the displays
        // were drawn with first, has the same.
        constexpr Fonts::Fit kFirst{.larger = 1.015f, .lower = 1.0f / 32.0f};

        // Clear texels between letters.
        constexpr u32 kGap = 1;

        u64 key(u32 font, u32 height, u32 character)
        {
            return (static_cast<u64>(font) << 48) | (static_cast<u64>(height) << 32) | character;
        }

        // What the font has for it.
        u32 found(TTF_Font* font, u32 character)
        {
            return TTF_FontHasGlyph(font, character) ? character : static_cast<u32>('?');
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

    Fonts::~Fonts()
    {
        shutdown();
    }

    bool Fonts::init(std::filesystem::path const& first)
    {
        started_ = TTF_Init();
        if (!started_)
        {
            log::error("fonts: SDL_ttf would not start: %s", SDL_GetError());
            return false;
        }
        if (!add(first, kFirst).has_value())
        {
            shutdown();
            return false;
        }
        image_.assign(size_t{kImageSize} * kImageSize, 0);
        changed_ = Area{0, 0, kImageSize, kImageSize};
        return true;
    }

    optional<u32> Fonts::add(std::filesystem::path const& file, Fit const& fit)
    {
        auto const known = std::ranges::find(faces_, file, &Face::file);
        if (known != faces_.end())
        {
            return static_cast<u32>(known - faces_.begin());
        }

        std::u8string const path = file.u8string();
        char const* const   name = reinterpret_cast<char const*>(path.c_str());
        TTF_Font* const     font = started_ ? TTF_OpenFont(name, kMeasured) : nullptr;
        if (font == nullptr)
        {
            log::error("fonts: %s: %s", name, SDL_GetError());
            return nullopt;
        }

        // Fitted to the texels, a letter would be another shape at every height.
        TTF_SetFontHinting(font, TTF_HINTING_NONE);
        f32 const up   = static_cast<f32>(TTF_GetFontAscent(font));
        f32 const down = static_cast<f32>(-TTF_GetFontDescent(font));
        if (!(up + down > 0.0f))
        {
            log::error("fonts: %s has no height", name);
            TTF_CloseFont(font);
            return nullopt;
        }
        faces_.push_back(Face{
            .file     = file,
            .font     = font,
            .size     = fit.larger * kMeasured / (up + down),
            .baseline = up / (up + down),
            .lower    = fit.lower,
            .steps    = {},
        });
        return static_cast<u32>(faces_.size()) - 1;
    }

    void Fonts::shutdown()
    {
        for (Face const& face : faces_)
        {
            TTF_CloseFont(face.font);
        }
        faces_.clear();
        if (started_)
        {
            TTF_Quit();
            started_ = false;
        }
        letters_.clear();
        image_.clear();
        shelf_x_      = 0;
        shelf_y_      = 0;
        shelf_height_ = 0;
        full_         = false;
        changed_      = {};
    }

    Fonts::Letter const& Fonts::letter(u32 character, f32 height, u32 font)
    {
        static constexpr Letter kNone{};
        if (font >= faces_.size())
        {
            return kNone;
        }
        u32 const  rounded = static_cast<u32>(std::clamp(std::lround(height), 1L, 0xffffL));
        u64 const  at      = key(font, rounded, character);
        auto const known   = letters_.find(at);
        return known != letters_.end() ? known->second
                                       : letters_.emplace(at, make(faces_[font], character, rounded)).first->second;
    }

    f32 Fonts::step(u32 character, u32 font)
    {
        if (font >= faces_.size())
        {
            return 0.0f;
        }
        Face&      face  = faces_[font];
        auto const known = face.steps.find(character);
        if (known != face.steps.end())
        {
            return known->second;
        }

        // From the large size, where rounding takes nothing away.
        int step = 0;
        TTF_SetFontSize(face.font, kMeasured);
        TTF_GetGlyphMetrics(face.font, found(face.font, character), nullptr, nullptr, nullptr, nullptr, &step);
        return face.steps.emplace(character, static_cast<f32>(step) / kMeasured * face.size).first->second;
    }

    f32 Fonts::width(string_view text, f32 height, u32 font)
    {
        i32 across = 0;
        each_character(text, [&](u32 character) { across += letter(character, height, font).step; });
        return static_cast<f32>(across);
    }

    Fonts::Area Fonts::take_changed()
    {
        return std::exchange(changed_, {});
    }

    Fonts::Letter Fonts::make(Face& face, u32 character, u32 height)
    {
        character        = found(face.font, character);
        f32 const line   = static_cast<f32>(height);

        // Encke.Api's DisplayFont works out the same, to know how wide text is.
        Letter letter;
        letter.step = static_cast<i32>(std::lround(step(character, static_cast<u32>(&face - faces_.data())) * line));

        int left = 0;
        int top  = 0;
        TTF_SetFontSize(face.font, face.size * line);
        if (!TTF_GetGlyphMetrics(face.font, character, &left, nullptr, nullptr, &top, nullptr))
        {
            return letter;
        }
        i32 const baseline = static_cast<i32>(std::ceil(face.baseline * line) + std::floor(face.lower * line + 0.5f));
        letter.left        = left;
        letter.top         = baseline - top;

        SDL_Surface* const drawn = TTF_GetGlyphImage(face.font, character, nullptr);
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

    bool Fonts::place(Letter& letter)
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
