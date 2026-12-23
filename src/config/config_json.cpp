#include "core/pch.hpp"

#include "config/config_json.hpp"

#include "core/log.hpp"

#include <glaze/glaze.hpp>

// Everything of glaze's the config files need, on its own because it is slow
// to compile: only a change to what they hold should pay for it.
namespace encke::config
{
    namespace
    {
        // Comments, since the files are written by hand. Unknown keys are an
        // error by default; missing ones have to be asked for.
        constexpr glz::opts kRead{.comments = true, .error_on_missing_keys = true};

        template<class T>
        bool read(T& out, string_view text, string_view source)
        {
            // glaze reads from a null-terminated buffer.
            string const buffer{text};
            if (glz::error_ctx const error = glz::read<kRead>(out, buffer))
            {
                string const message = glz::format_error(error, buffer);
                log::error("%.*s: %s", static_cast<int>(source.size()), source.data(), message.c_str());
                return false;
            }
            return true;
        }
    }

    bool read_json(Render& out, string_view text, string_view source)
    {
        return read(out, text, source);
    }

    bool read_json(Terrain& out, string_view text, string_view source)
    {
        return read(out, text, source);
    }

    bool read_json(Physics& out, string_view text, string_view source)
    {
        return read(out, text, source);
    }
}
