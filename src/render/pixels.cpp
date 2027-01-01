#include "core/pch.hpp"

#include "render/pixels.hpp"

#include "core/log.hpp"
#include "platform/paths.hpp"

#include <SDL3_image/SDL_image.h>

#include <cmath>
#include <cstring>

namespace encke
{
    namespace
    {
        // Takes ownership of `loaded`.
        bool to_rgba(SDL_Surface* loaded, char const* what, Pixels& pixels)
        {
            if (loaded == nullptr)
            {
                log::error("%s: %s", what, SDL_GetError());
                return false;
            }

            SDL_Surface* const rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
            SDL_DestroySurface(loaded);
            if (rgba == nullptr)
            {
                log::error("%s: conversion to RGBA failed: %s", what, SDL_GetError());
                return false;
            }

            pixels.width  = static_cast<u32>(rgba->w);
            pixels.height = static_cast<u32>(rgba->h);

            // The surface's rows may be padded; the upload wants them packed.
            size_t const row = size_t{pixels.width} * 4;
            pixels.rgba.resize(row * pixels.height);
            auto const* const source = static_cast<u8 const*>(rgba->pixels);
            for (u32 y = 0; y < pixels.height; ++y)
            {
                std::memcpy(pixels.rgba.data() + row * y,
                            source + static_cast<size_t>(rgba->pitch) * y, row);
            }

            SDL_DestroySurface(rgba);
            return true;
        }
    }

    bool load_pixels(string const& path, Pixels& pixels)
    {
        return to_rgba(IMG_Load(path.c_str()), path.c_str(), pixels);
    }

    bool decode_pixels(span<byte const> encoded, char const* what, Pixels& pixels)
    {
        SDL_IOStream* const stream = SDL_IOFromConstMem(encoded.data(), encoded.size());
        if (stream == nullptr)
        {
            log::error("%s: %s", what, SDL_GetError());
            return false;
        }

        // true: IMG_Load_IO closes the stream, success or not.
        return to_rgba(IMG_Load_IO(stream, true), what, pixels);
    }

    void premultiply_alpha(Pixels& pixels)
    {
        static array<f32, 256> const linear = [] {
            array<f32, 256> table{};
            for (size_t value = 0; value < table.size(); ++value)
            {
                f32 const c  = static_cast<f32>(value) / 255.0f;
                table[value] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
            }
            return table;
        }();
        for (size_t texel = 0; texel + 3 < pixels.rgba.size(); texel += 4)
        {
            u8 const alpha = pixels.rgba[texel + 3];
            if (alpha == 255)
            {
                continue;
            }
            for (size_t part = texel; part < texel + 3; ++part)
            {
                f32 const c = linear[pixels.rgba[part]] * static_cast<f32>(alpha) / 255.0f;
                f32 const s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
                pixels.rgba[part] = static_cast<u8>(std::lround(s * 255.0f));
            }
        }
    }

    bool save_png(string const& path, Pixels const& pixels)
    {
        // SDL only reads through the pointer here, whatever its constness.
        SDL_Surface* const surface = SDL_CreateSurfaceFrom(
            static_cast<int>(pixels.width), static_cast<int>(pixels.height), SDL_PIXELFORMAT_RGBA32,
            const_cast<u8*>(pixels.rgba.data()), static_cast<int>(pixels.width * 4u));
        if (surface == nullptr)
        {
            log::error("%s: %s", path.c_str(), SDL_GetError());
            return false;
        }

        bool const saved = IMG_SavePNG(surface, path.c_str());
        if (!saved)
        {
            log::error("%s: %s", path.c_str(), SDL_GetError());
        }
        SDL_DestroySurface(surface);
        return saved;
    }

    string asset_path(string_view relative)
    {
        // Forward slashes throughout: a model's textures are found by its path.
        static string const root = [] {
            std::u8string const text = asset_directory().generic_u8string();
            return string{reinterpret_cast<char const*>(text.data()), text.size()};
        }();
        return root + "/" + string{relative};
    }
}
