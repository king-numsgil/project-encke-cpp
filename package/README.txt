ENCKE, development build
========================

A space sim I'm building, still very early. You sit in the pilot's seat of the
Vera Rubin, 400 km above the Earth, and everything is switched off. Starting her
is most of the game right now. After that you can fly her around. She's in a real
orbit, and the Moon is out there too, but it's a long trip.

There is no sound and nothing to dock with yet. Expect bugs.


WHAT YOU NEED

  - 64-bit Windows 10 or 11
  - a processor with AVX2 (Intel from 2013 on, AMD from 2015 on, bar some
    cheap ones)
  - a graphics card that does Vulkan 1.3, with a recent driver. A GTX 1070 is
    fine. The Intel graphics built into older processors won't do (I know the
    HD 630 doesn't work)

Unzip the whole folder somewhere you can write to, so not Program Files, and run
encke.exe. Windows will probably say it doesn't know the program, because the
build isn't signed. Click "More info", then "Run anyway".


SAVING

The game starts on a menu. Type a name for your universe and press Create. Next
time, Continue takes you back to it.

It saves every five minutes and when you leave through the menu (Escape, then
"Save and quit"). The three saves before the last one are kept, under "Older
saves". The game doesn't pause while the menu is open.


STARTING THE SHIP

Look at a button and left-click it. Hold the right mouse button to zoom in, or
you won't be able to read much.

There are small panels on both armrests and a big one on each side of you. The
big ones have tabs along the bottom edge.

 1. Left armrest: BATTERY to ON. The big left panel lights up.
 2. On its POWER tab, set bank 1 to COOL. Wait about 12 seconds for the button
    to go from orange to green, then set the bank to A.
 3. Same tab: AVIONICS 1 to A.
 4. Right armrest: MFD POWER and DOME POWER to ON. You have screens now, and
    the small thrusters work.
 5. Banks 2, 3 and 4 to COOL. When they're green, put 2 and 3 on A, and 4 on B.
 6. TORCH, on the right half of that tab: tick A.
 7. COOLING tab: both loops to HEAT. The lithium takes about 30 seconds to
    melt. When both are green, turn on all four pumps.
 8. Big right panel, TORCH tab, left to right: FIELD, PELLETS, LASERS, IGNITE,
    TAP. The lasers need 10 seconds to warm up.
 9. Hold Left Shift. That's the main drive.

If something trips, fix the cause and press RESET, on the POWER or COOLING tab.
You can't break the ship that way. You can with OVERRIDE, on the TORCH tab. It
lets you light the torch without its magnetic field, and that wrecks the nozzle.
The only repair is loading an older save, or starting a new universe.

The right screen shows your orbit. If it says IMPACT, you're going to hit
something.


FLYING

  mouse                 look around
  right button, held    zoom in
  Left Shift            main drive
  Left Ctrl             back up, on the thrusters
  Space, held           boost: half as much thrust again, and more heat
  W / S                 nose down / up
  A / D                 roll
  Q / E                 yaw
  arrow keys            slide sideways, up and down
  Z                     flight assist (stops the turn when you let go)
  7, 8, 9               next page on the left, middle, right screen
  X                     leave the seat with a jetpack, and come back
  Alt                   free the mouse, and take it back
  F7                    change the controls, set up a joystick
  Escape                the menu: save, load, quit

With the jetpack, WASD moves you, Space and Ctrl go up and down, Q and E roll,
and the mouse wheel sets how fast you go. It goes through walls for now. Once the
battery is on, go two decks down to the commons and look at the wall.


THE OTHER SCENE

There's also a planet with terrain you can walk on, and an older ship parked on
it. Open a terminal in this folder (right-click, "Open in Terminal") and run:

    .\encke.exe --scene field

The first start takes a while longer, and the ground sharpens as it loads. WASD
walks, Shift sprints, Space jumps, X is the jetpack. Nothing is saved there, and
Escape quits without asking.


WHEN IT BREAKS

Send me encke.log, from this folder, and tell me what you were doing. Get it
before you start the game twice more: it keeps the last run as
encke-previous.log and nothing older.

If the game said it wrote a crash report, send that too. Those are in
%APPDATA%\encke\crashes (paste that into the Explorer address bar). Your
saves, controls and other settings are in %APPDATA%\encke. A new version of the
game finds them there. To uninstall, delete that folder and this one.


Everybody's licences are in the licences folder. The helmet in the field scene
is "Battle Damaged Sci-fi Helmet - PBR" by theblueturtle_, converted to glTF by
ctxwing. It's CC BY-NC, so don't sell this.
