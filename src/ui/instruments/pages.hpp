#pragma once

#include "render/instrument_atlas.hpp"
#include "ui/instruments/flight_data.hpp"

// The pages of the multifunction displays. A page is a function that draws
// with ImGui, inside a window the size of the display that has no frame,
// title or input. A new one is a file here, a line below, and a place in
// kPages.

namespace encke::instruments
{
    using Page = void (*)(Readings const& readings);

    void flight_page(Readings const& readings);
    void standby_page(Readings const& readings);   // nothing to show yet

    // What each display shows, by slot (kMfds): left, centre, right.
    inline constexpr array<Page, kMfds.size()> kPages{{standby_page, flight_page, standby_page}};
}
