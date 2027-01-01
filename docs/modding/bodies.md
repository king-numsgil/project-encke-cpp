# Planets, moons and the way between them

This guide builds `moonlet`: a second moon of the Earth, and a page that lists the moons and says
which one the ship is on her way to. All of it is in [`examples/moonlet/`](examples/moonlet/). To
try it, copy that folder to `mods/` and build.

## Who pulls

One body pulls on a ship at a time. Every planet and moon has a **sphere of influence**, and the
one whose sphere she is in is the body she is about. The Moon's goes 66,000 km out from it, and the
Earth's 925,000 km. Past a moon's edge the body it goes round pulls, and past the Earth's the Sun.
You do not set how far a sphere goes: it follows from the masses and the orbit.

A body's mass is not written down either. It follows from `radius` and `surface_gravity`.

## A moon without code

A patch puts one in the scene that a game begins in:

```json
{
    "op": "add",
    "path": "/bodies/moonlet",
    "value": {
        "orbit": {
            "body": "earth",
            "half_axis": 100000000,
            "eccentricity": 0.01,
            "inclination": 62,
            "node": 0,
            "periapsis": 0,
            "start": 90
        },
        "radius": 200000,
        "surface_gravity": 0.2,
        "colour": [0.5, 0.42, 0.34],
        "roughness": 0.95,
        "sky_fill": 0.1,
        "segments": 48
    }
}
```

Every key is explained in the game's [`scenes/space.json`](../../mods/base/scenes/space.json).
`start` is where it is as a new game begins, and a save goes on from where it had got to. Bodies do
not pull on one another, so nothing disturbs an orbit, however close two of them come.

Code can do the same with `SimWorld.AddBody`, which returns the `CelestialBody`. Give an
`OrbitPlan` the one that it goes round, so add that first.

## Where things are

`ShipReadings.Body` is the body the ship is about, and `Place` and `Velocity` are hers from its
centre. Its `Moons` go round it, and `At` says where one is:

```csharp
foreach (CelestialBody moon in body.Moons)
{
    // Both places are from the centre of the body they go round.
    double distance = (moon.At(now.Clock).Place - now.Place).Length;
```

- **Each place is from the centre of what it goes round.** There are no places from the middle of
  everything. To get from a moon to its planet's own frame, add what `At` returns for the moon.
- **Ask with the clock of the readings**, `ShipReadings.Clock`, in seconds since the universe
  began. With a later one, `At` says where the moon will be.
- As the ship crosses into another sphere, `Body` changes, and `Place`, `Velocity` and `Speed` with
  it, all in the same step. Do not compare them with those of a moment before without looking at
  `Body`.

## Where she is going

`ShipReadings.FindEncounter` looks ahead along her path, engines off, and returns the next crossing
into another sphere, or null if she stays where she is or meets the ground first:

```csharp
if (now != _readings)
{
    _readings = now;
    _next = now.FindEncounter();
}
```

It follows the ship and the moons through many places, so ask once for each `Held` reading, and not
every frame. An `Encounter` has the `Body` she comes to, the `Seconds` until then, and the `Path` she
takes about it from there, whose `Periapsis` is how close she passes. `Enters` is false when she
leaves the body she is about for the one it goes round.

It finds the first crossing only, and looks no further than once round. `Encounter.Next` does the same for
anything else that falls, and `Orbit.Fall` says where that is after some time.
