# Instruments

What the ship shows its pilot: the pages on the multifunction displays under
the dome, and the overlay on the dome itself. They exist only with a flown
ship (`ShipFlight`), so the field scene's displays keep their own glow.

## Where to change what

| To change | Edit |
| --- | --- |
| the dome's colours and sizes, where a tape lies, the arrows' margin | `ui/instruments/style.hpp` |
| the pages' colours and sizes | `mods/base/Pages/Style.cs` |
| which displays and panels a ship has, their size and first page | `displays` in the ship's file, `mods/base/ships/` |
| a ship's switches, what they start at, and what they light | `knobs`, and `power` of `displays` and `domes`, in the ship's file |
| how a panel's switches look | `mods/base/Pages/KnobButton.cs`, and `SwitchesPage.cs` for the armrests' |
| the power panel | `mods/base/Pages/PowerPanelPage.cs`; what it shows, `mods/base/Power` (`docs/ship-systems.md`) |
| add a value of a ship's system for pages to show | a gauge: the system sets it, and `ShipInstruments.Gauge` reads it (`docs/ship-systems.md`) |
| the tabs, and the dot where the player points | `DisplayTabs` in Encke.Api |
| which keys step which displays | `mods/base/Pages/DisplayKeys.cs` |
| what a page says | its own file, such as `mods/base/Pages/FlightPage.cs` |
| add a page | a class in `mods/base/Pages`, registered in `BaseClientMod` (`docs/modding/display-pages.md`) |
| add a value of the engine's for pages to show | `FlightData` and `gather()` in `ui/instruments/flight_data`, `ShipData` in `managed/wire.json`, `ship_data()` in `pages.cpp`, `ShipReadings` in Encke.Api |
| add a kind of shape for pages to draw | `DrawKind` in `managed/wire.json`, `DisplayCanvas` in Encke.Api, `ui/instruments/page_painter`, and if the painter lacks it `ui/paint/painter` and `shaders/paint.slang` |
| the displays' own font | `assets/fonts`, `Game::init`, and the two numbers that fit it to its line in `ui/paint/font.cpp` |
| a font of the game's pages | `mods/base/fonts`, loaded with `Displays.LoadFont` |
| how blocks are laid out, and the ready parts | `DisplayLayout` in Encke.Api: what there is in `DisplayLayout.cs`, where it goes in `DisplayLayout.Solve.cs` |
| the tapes and arrows | `ui/instruments/dome_hud`, over the tested geometry in `dome_math` |
| the crosshair and the heading's markers | `shaders/lib/hud.slang` |
| the displays' resolution, and the room there is for them | `render/instrument_atlas.hpp` |
| brightness, the zoom | `instruments` and `seat` in `assets/config/render.json` |

## How it works

- `Pages` needs no window. Each frame it gathers `FlightData`, has the mods draw their
  pages into lists of commands (`docs/mods.md`), and tells the scene what has power and
  what glows. A played test (`tests/game`) reads a display's text from there.
- `Instruments` paints them, the dome's overlay first and then each page in its own clip,
  with our own 2D renderer, `ui/paint`. ImGui has no part in it: that is the debug
  windows', the bindings editor's and, until there is something better to type a name
  in, the universe menu's.
- **`ui/paint`** is three parts. `Painter` takes down shapes, `Fonts` has the letters, and
  `PaintVulkan` draws both. A shape is a rectangle, one instance, and
  `shaders/paint.slang` works out what of each pixel it covers: a box, an edge, a ring, an
  arc, an arrow, a letter or a picture. So curves are smooth at any size, and a page is one
  draw, and one more for each time its clip changes. A new
  kind of shape is a `Kind`, a function of `Painter`'s and a case in the shader.
- A clip is the scissor, on whole texels, and has no round corners. C# works out what nested
  ones have in common, so the engine is told of one rectangle at a time; the tabs are
  drawn after the page's last clip is taken off, whatever it forgot.
- A gradient mixes its two colours in sRGB, as paint programs and CSS do, and premultiplied, so
  that one that fades out keeps its colour. What is see-through still blends with what is
  under it in linear light, as everything here does.
- **Pictures** are named as the client halves start. C# finds the file and reads its size from
  its header, so that a mistake stops the game there; the engine gets its path through
  `EngineApi.add_image` and loads it as any texture asset (`AssetManager::load_image`).
  `Game::page_images` has them by their numbers, and a page's commands name them by those.
  Each is a texture of its own, with mips. Its colours are premultiplied as it is decoded,
  in linear light, or the unseen colour of clear texels would bleed into its edges.
- Coverage is the part of a pixel's square that is inside, so a line thinner than a texel
  is faint and not broken, and boxes that share an edge on a texel leave no seam.
- SDL_ttf makes the letters, unhinted, each at each height it is wanted in, in whole texels,
  and `Fonts` keeps them in one image. They lie on texels, a whole number apart, so they are as
  sharp as they can be and a line's width is the sum of its letters' steps. Font 0 is ProggyForever,
  `assets/fonts`, which is also what ImGui has built in; a test holds the spacing to ImGui's, for
  which the cockpit's pages were laid out.
- **Mods add fonts** as the client halves start (`EngineApi.add_font`), and a text's command says
  which it is in. `Game` has the fonts, not `Instruments`, since pages measure text whether or
  not anything paints them. C# asks for a letter's step once, as a share of the line's height
  (`EngineApi.font_step`), and rounds it to texels itself as `Fonts::make` does. The two have
  to round alike, or text would wrap where it need not. `DisplayInfo.scale` is there for that.
- **Layout** is C# alone (`DisplayLayout`): a page opens blocks in one another, anew every
  frame, and where they go is worked out as the layout closes. Widths come first, then text
  wraps, then heights. It comes out as the same commands that a page could have written, so the
  engine knows nothing of it. Its blocks lie in arrays that stay, and make no garbage. A button is
  drawn once its place is known, so it lights up in the same frame it is pointed at.
- **How far a list is scrolled is part of the ship**, by decision, as the page on a display is:
  everyone aboard sees the same, and it is saved. The wheel, the action `scroll`, and a press of
  the list's bar become the command `encke:scroll_list`, with the place to go to. `ShipDisplay` has
  the places by page and list, the last 32 that were scrolled, as anyone can send a name.
  Only the client knows how long a list is, so it keeps to its ends there, and one that has
  become shorter is shown to its end. It moves at once, without gliding.
- The pages are C#, the game mod's: `flight`, `orbit`, `power` and `standby`. The actions
  `next_page_left`, `next_page_centre` and `next_page_right` step the pilot's
  three displays on, while the pilot is in the seat. The dome's overlay is still
  C++.
- `flight` has a layout for a wide display, with the dial beside the numbers, and one for
  the narrow ones, with the bars under both. `orbit` has its drawing over the numbers, or
  beside them.
- The engine gives pages the ship's place and velocity about the body that pulls on her, which
  body that is, and the clock. `Orbit` in Encke.Api works out the path from those. Altitude and
  speed on the flight page are about the same body.
- **The next crossing** into another sphere of influence is found in C# (`Encounter.Next`): out past
  the edge, or into a moon's. Steps along the path are as long as the gap to the moon's sphere
  takes to close at the fastest both can go, so none jumps over a meeting, and then it is
  halved down to a millisecond. The page asks for it once for each held readings, ten times a
  second, and shows `MOON IN` and `PASS AT` in place of the period and the eccentricity. It looks one
  round ahead and finds one crossing, not the one after it.
- The Moon is drawn where it is now once the path goes half way out to it, and, when she is to
  meet it, also where it will be as she comes into its sphere, with the sphere around it.
- The orbit is drawn seen from over its plane, with the ascending node to the right, so
  that it stays put while the lowest point wanders on an orbit that is nearly round. Under
  an eccentricity of 1e-4 the page gives no times to the ends and does not mark them.
- Every display is its own, whichever seat it is at. Two seats are one model, and
  so have screens of the same names: a display in the ship's file has a name of its
  own and says which of the ship's models it is in, and which screen there.
- **What a display shows is part of the ship**, by decision: everyone aboard sees
  the same page on it, and a save will have it. `ShipDisplays` in Encke.Api holds
  it for every ship by the page's full name, and the simulation half's copy counts. The
  client half asks by a command, `encke:show_page`, which arrives before the next
  step, and hears of the change over the ship's bus (`docs/ship-systems.md`); `DisplayBoard` remembers what it asked for until then, so that two presses
  in one frame count as two. Whatever a page comes to have settings for goes the
  same way: a page is one object for all its displays, and holds none.
- A mistake in a display stops the game with a crash report, as a mod's exception
  does: a first page that no mod has, on any ship, as the game begins; and on the
  player's ship too many displays to draw, or a screen its model does not have,
  which shows once that has loaded (`Scene::mistake`). A size that is not the
  mesh's only stretches the pages, and is a warning in the log.
- A page's units are 1/512 of its display's height, so a page does not change
  with a display's resolution, and its width goes by the display's proportions.
  `page_painter` turns its commands into the painter's
  shapes and leaves out any with a number that is not finite.
- Pages and the overlay draw from `Readings`: `live` for what moves, tapes, bars
  and arrows, and `held` for numbers, which follow every `kNumberSeconds`. A
  number that changed every frame could not be read, and TAA smeared it. The
  wait counts from when the ship began to change, so captures repeat.
- **Where a letter lies in the fonts' image must not show.** The order letters are first
  drawn in depends on which model loads first. With a sampler, its place changed a few
  pixels by a rounding, which auto-exposure metered and spread as one step of brightness over
  the picture: runs of `flight.json` came out one of two ways. So the shader reads the four
  texels itself and weighs them by the place in the letter alone. Pinning `ev100` is what
  showed the few pixels at fault.
- The fonts' image is never packed afresh. Pages with enough large text could fill it; then
  letters are left out, with a line in the log.
- All of it goes into one image, laid out by `render/instrument_atlas`: the dome's
  overlay, and under it a region for each display of the ship the player is aboard,
  in rows, in the order of the ship's file. The Vera Rubin's eight displays, a pair of
  control panels, four armrest panels and the commons' wall fill it. A panel under `kSmallPanel`
  high gets half a display's texels, and a screen over `kLargeScreen` twice as many, as people
  stand in front of it. Changing the image's height moves a few percent of the pixels of every
  capture with the dome or a display in it, nearly all by one level and some on sharp edges by
  more. To tell that from a real change, take the new display out again and put the old height
  back: every capture must then match.
  The renderer knows it only as an `Overlay` (`set_instruments`), recorded before
  everything else, since it binds its own buffers. It is cleared to nothing,
  so colour comes out multiplied by coverage.
- A display is a node whose glTF extras name the `screen` that one of the ship's
  displays does, in the model it says. It gets an `InstrumentScreen`, its object flag 32 and its region of the image, and only
  glows, as the domes do (`docs/renderer.md`).
- The image has no mips. `lib/instruments` averages the texels under a pixel,
  so that a page read from the seat does not crawl.
- Pages and the overlay are not metered by the sensor's exposure, being added
  in the G-buffer over its finished picture.

## Knobs, panels and touch

- A front seat has three **MFDs**, `pilot_mfd_left`, `_centre` and `_right`; two
  **armrest panels**, `pilot_armrest_left` and `_right`; and beside it two large
  **control panels**. The pilot's left, `pilot_control_left`, starts the ship's power
  and her cooling, and moves her legs and fins; `pilot_control_right` starts the torch and the candles and sets their neon.
  Which of them the lever works is on the left armrest, beside it, with the battery, and the
  right one has the displays' and the dome's power, and leans the seat back. A display's
  name is the seat, what it is there, and which.
- A **knob** is whatever can be set by hand: a name, a label, and positions, the first
  of which is off. The ship's file declares them. `ShipKnobs` in Encke.Api has how they
  stand, in the simulation half, and one command turns any of them,
  `encke:turn_knob`, whoever asks: a finger, a scenario's `knob` step, later a crewmate
  or automation. A system may turn one back by itself, as a breaker that trips.
- The Vera Rubin starts **cold and dark**, by decision. A display or dome is lit while
  every knob and gauge in its `power` is on: for hers, the seat's own switch and the
  avionics (`docs/ship-systems.md`), and for the control panel the battery, which is one
  for the ship and on both front seats. The torchship has no knobs, and its displays are
  always lit.
- One without power is dark glass: `Scene::set_lit` takes it from the extract, so its
  own material shows. A dark dome does not show the sensor either, and with every dome
  dark the sensor is not drawn.
- A **panel** is a display with a list of `knobs`: the two on each front seat's
  armrests, always lit, and the pilot's two control panels. It has tabs only if the
  ship's file gives it `pages`, as it does the control panels, POWER, COOLING and HULL on the
  left and TORCH and CANDLES on the right, and for those alone. It shows only pages registered for
  panels.
- **The commons' wall**, `commons_wall`, is a panel in the ship's file, one without knobs: so it
  has no tabs, and its page is not among the cockpit's. It is lit by the battery alone. What it
  shows is a screensaver so far, by decision, in the ship's brand, Dark Halo
  (`docs/roadmap.md`). `Galaxy` has the stars: the outer ones go as fast as the inner, the flat
  rotation curve that Vera Rubin measured, while the arms turn as one and stars light up as they
  pass through, or they would wind up within minutes. It goes by the planets' clock, so it
  carries on through a save and stands still in a scenario.
- `KnobButton` has the buttons that panels share: one for a position, one that toggles,
  one that steps a knob on or back, and one under a guard, which the first press only
  opens.
- Each display has a **tab** for each page along its bottom edge, so a page has 460 of
  the 512 units. Those there is no room for are reached by one tab back and one on.
- **Pointing** (`render/pointing`, `App::pointed_at`) is a ray from the eye: through the
  middle of the view while the mouse turns the head, through its cursor while Alt has let
  it go, unless the overlay has it. It meets the displays of the pilot's own seat
  alone (`pilot_model`), as flat rectangles found from their meshes' UVs, and nothing is
  in its way: a model over a panel would hide it but not stop a finger.
- A ring marks the spot, sized in metres by the display's height in the ship's file, so
  it is as large on an armrest's panel as on a display. On a panel it has a dark edge,
  or it would be lost on a lit button.
- The action `press` presses. Where the ray lands crosses with the input, and .NET
  finds what is there from what the page drew last, which is what the player saw.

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
- Every dome shows the same overlay, laid out for the first one's extent. That
  stays right when seats recline each their own way: a dome is a display, not a
  window, and what is ahead stays in one place on it.

## Known gaps

- The copilot's right display says STANDBY. The navball is to be a small 3D render
  shown as an image on a page.
- The pilot's displays and panels are the only ones in reach, since no other seat can
  be sat in; a scenario's `page` and `knob` steps reach them all.
- Any player may change any display or knob: the simulation does not ask which seat
  they are in, or whether they are aboard.
- Every lit display of the ship is drawn every frame, seen or not, and each has its room in the
  image for good. That does for one wall. Once more decks have screens, room is to go to
  those the player is near.
- The commons' wall cannot be touched, since only the pilot's seat has hands.
- Only the displays of the player's own ship are drawn. Another's stay dark.
- The copilot's control panels, and those at the rear seats, are blank.
- The flight page's dial ends at 6 g. Boosted at the most neon, she gives more, which
  only its figure shows.
