# Instruments

What the ship shows its pilot: the pages on the multifunction displays under
the dome, and the overlay on the dome itself. They exist only with a flown
ship (`ShipFlight`), so the field scene's displays keep their own glow.

## Where to change what

| To change | Edit |
| --- | --- |
| the dome's colours and sizes, where a tape lies, the arrows' margin | `ui/instruments/style.hpp` |
| the pages' colours and sizes | `mods/base/Pages/Style.cs` |
| which page a display starts with | `mods/base/BaseClientMod.cs` |
| what a page says | its own file, such as `mods/base/Pages/FlightPage.cs` |
| add a page | a class in `mods/base/Pages`, registered in `BaseClientMod` (`docs/modding/display-pages.md`) |
| add a value for pages to show | `FlightData` and `gather()` in `ui/instruments/flight_data`, `ShipData` in `managed/wire.json`, `ship_data()` in `instruments.cpp`, `ShipReadings` in Encke.Api |
| add a kind of shape for pages to draw | `DrawKind` in `managed/wire.json`, `DisplayCanvas` in Encke.Api, `ui/instruments/page_painter` |
| the tapes and arrows | `ui/instruments/dome_hud`, over the tested geometry in `dome_math` |
| the crosshair and the heading's markers | `shaders/lib/hud.slang` |
| add a display, or its resolution | `kMfds` in `render/instrument_atlas.hpp` |
| brightness, the zoom | `instruments` and `seat` in `assets/config/render.json` |

## How it works

- `Instruments` is a second ImGui context, apart from the overlay's, with an
  ImPlot of its own. It takes no input and keeps no settings. Each frame it
  gathers `FlightData`, has the mods draw their pages (`docs/mods.md`), draws the
  dome's overlay on its background list and paints each page in a window the
  size of its display.
- The pages are C#, the game mod's: `flight`, `drive` and `standby`. The left
  display starts with `drive`, the centre one with `flight` and the right one with
  `standby`; the actions `next_page_left`, `next_page_centre` and
  `next_page_right` step them on. The dome's overlay is still C++.
- A page's units are 1/512 of its display's height, so a page does not change
  with a display's resolution. `page_painter` turns its commands into ImGui's
  shapes and leaves out any with a number that is not finite.
- Pages and the overlay draw from `Readings`: `live` for what moves, tapes, bars
  and arrows, and `held` for numbers, which follow every `kNumberSeconds`. A
  number that changed every frame could not be read, and TAA smeared it. The
  wait counts from when the ship began to change, so captures repeat.
- Every character is baked into the font's image up front, in a fixed order
  (`Instruments::bake`): the dome's height, then those in the pages' commands as
  they come. The dome's come first so that no page, a mod's included, moves
  them, which changes a few of their pixels in every capture. Nothing is drawn
  until the dome's model is there to say how high its text is, or, on a ship
  without one, until loading is done. The image is large from the start, since
  ImGui packs all of it afresh to grow it; pages with enough large text could
  still fill it. Baked as first drawn, characters lay in one order or another
  by whether the dome's model had loaded by the first frame. That changed a
  few pixels of text by a rounding, which auto-exposure metered and spread
  as one step of brightness over the picture: runs of `flight.json` came out
  one of two ways. Pinning `ev100` is what showed the few pixels at fault.
- All of it goes into one image, laid out by `render/instrument_atlas`. The
  renderer knows it only as an `Overlay` (`set_instruments`), recorded before
  everything else, since it binds its own buffers. It is cleared to nothing,
  so colour comes out multiplied by coverage.
- A display is a node whose glTF extras name a `screen` in `kMfds`. It gets an
  `InstrumentScreen`, its object flag 32 and its region of the image, and only
  glows, as the domes do (`docs/renderer.md`).
- The image has no mips. `lib/instruments` averages the texels under a pixel,
  so that a page read from the seat does not crawl.
- Pages and the overlay are not metered by the sensor's exposure, being added
  in the G-buffer over its finished picture.

## The dome

- The overlay is in the dome's angular UVs, 2:1. Its columns are meridians and
  close in further up, so what is drawn high is widened to match
  (`unsqueezed`).
- At the left, the throttle as a bar, green for the main drive, orange astern
  or boosted, and the speed.
- The heading tape across and the elevation tape at the right read where the bow
  points against axes fixed among the stars: heading from the world's +X,
  growing to the right with north up, elevation toward north, which is the
  Earth's. They say nothing of the horizon below, by choice. Pointing near
  north or south, heading swings fast and means little; a roll does not show.
- An arrow stands for prograde (green) or retrograde (orange) while the dome
  does not show the marker, `kArrowMargin` in from the rim, where the shortest
  turn onto it leaves the dome, with the degrees left to turn. There is none
  within `kArrowAstern` of dead astern, where retrograde lies through any
  straight burn: every turn is as short there, and noise sent the arrow
  round the rim.
- Every dome shows the same overlay, laid out for the first one's extent.

## Known gaps

- The two side displays say STANDBY. The navball is to be a small 3D render
  shown as an image on a page.
- Pages are drawn square and stretched over the screen, and the Vera Rubin's are
  wider than high, the centre one most: its text comes out wide.
- No touching the displays, and no choosing pages in flight.
- The large panels beside the seat are plain parts of its model, not screens.
