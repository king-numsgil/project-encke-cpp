using Encke.Base.Shipbuilding;

namespace Encke.Base.World;

/// <summary>What a save has of how a ship is made: names, so that she gets whatever changes in the files.</summary>
/// <param name="Loadout">The loadout she began with, which says what kind of ship she is.</param>
/// <param name="Modules">What is in her slots, by their names.</param>
public sealed record ShipFit(string Loadout, OrderedDictionary<string, string> Modules);

/// <summary>A ship that this mod put in the world.</summary>
/// <param name="Id">Which.</param>
/// <param name="Fit">How she is made.</param>
/// <param name="Flying">Her systems, or null for one that does not fly.</param>
public sealed record PlacedShip(ShipId Id, ShipFit Fit, FlyingShip? Flying)
{
    /// <summary>Writes her down.</summary>
    /// <param name="save">Where to.</param>
    public void Save(SaveWriter save)
    {
        save.Write(Id, "fit", Fit);
        Flying?.Save(save, Id);
    }
}

/// <summary>What this mod put in the world.</summary>
/// <param name="Ships">Each ship, in the order they came.</param>
/// <param name="Entries">
/// The scene's ships that this universe has had, by their names in its file, those that are
/// gone since included. A save has them, so that a ship added to the file later comes to
/// universes that began without it, and one that was lost does not come back.
/// </param>
public sealed record BuiltScene(List<PlacedShip> Ships, List<string> Entries)
{
    private const string EntriesName = "scene_ships";

    /// <summary>Writes it all down.</summary>
    /// <param name="save">Where to.</param>
    public void Save(SaveWriter save)
    {
        save.Write(EntriesName, Entries);
        foreach (PlacedShip ship in Ships)
        {
            ship.Save(save);
        }
    }

    /// <summary>The <see cref="Entries"/> of a save.</summary>
    /// <param name="saved">The save.</param>
    /// <param name="all">What to say if it does not tell: better a ship too few than the player's twice.</param>
    public static List<string> EntriesOf(SavedGame saved, IEnumerable<string> all) => saved.Read(EntriesName, new List<string>(all));
}

/// <summary>Puts a scene's file in the world.</summary>
public static class SceneBuilder
{
    /// <summary>Builds the scene the game starts in.</summary>
    /// <param name="mod">The game's mod, to read files with.</param>
    /// <param name="world">Where to build it.</param>
    /// <param name="saved">What the game goes on from, whose ships come before those of the scene that it has not had, or null for a new one.</param>
    /// <returns>What is in it.</returns>
    /// <exception cref="InvalidDataException">A file does not read, or makes no sense; the message says which and why.</exception>
    public static BuiltScene Build(ModContext mod, SimWorld world, SavedGame? saved = null)
    {
        string file = $"scenes/{world.Scene}.json";
        SceneFile scene = mod.ReadJson<SceneFile>(file);
        var shipyard = new Shipyard(mod);
        var bodies = new Dictionary<string, BodyPlan>();
        var placed = new List<PlacedShip>();

        // Says which entry of the file was at fault.
        void Each<T>(string kind, IEnumerable<KeyValuePair<string, T>>? entries, Action<string, T> add)
        {
            foreach ((string name, T entry) in entries ?? [])
            {
                try
                {
                    add(name, entry);
                }
                catch (Exception e) when (e is InvalidDataException or ArgumentException or InvalidOperationException)
                {
                    throw new InvalidDataException($"{file}: {kind}, \"{name}\": {e.Message}", e);
                }
            }
        }

        BodyPlan Body(string name) => bodies.TryGetValue(name, out BodyPlan? body)
            ? body
            : throw new InvalidDataException($"there is no body \"{name}\" before it");

        Vec3 Place(Vec3? at, AroundBody? around) => (at, around) switch
        {
            ({ } position, null) => position,
            (null, { } far) => Body(far.Body).Position + new Compass(far.Latitude, far.Longitude).Up * far.Distance,
            _ => throw new InvalidDataException("it needs one of \"at\" and \"around\""),
        };

        Each("bodies", scene.Bodies, (name, body) =>
        {
            var plan = new BodyPlan(Place(body.At, body.Around), body.Radius, body.SurfaceGravity, body.Colour,
                body.Roughness, body.SkyFill, body.Segments, body.Atmosphere);
            world.AddBody(name, plan);
            bodies.Add(name, plan);
        });
        Each("stars", scene.Stars, (_, star) => world.AddStar(new StarPlan(Place(star.At, star.Around), star.LuminousIntensity, star.Colour)));
        List<string> entries = [];
        if (saved is not null)
        {
            entries = BuiltScene.EntriesOf(saved, scene.Ships?.Select(s => s.Key) ?? []);
            foreach (SavedShip ship in saved.Ships)
            {
                if (ship.Mod == mod.Id)
                {
                    placed.Add(Restore(shipyard, world, ship));
                }
            }
        }
        Each("ships", scene.Ships, (name, ship) =>
        {
            if (entries.Contains(name))
            {
                return;
            }
            entries.Add(name);
            BuiltShip built = shipyard.Build(ship.Loadout);
            if (ship.Flown && built.Limits is null)
            {
                throw new InvalidDataException($"{ship.Loadout} has no engines to fly on");
            }

            Pose pose;
            Vec3 velocity = ship.Velocity;
            if (ship is { Over: { } over, OnGround: null })
            {
                BodyPlan body = Body(over.Body);
                var compass = new Compass(over.Latitude, over.Longitude);
                double distance = body.Radius + over.Altitude;
                pose = new Pose(body.Position + compass.Up * distance, compass.Facing(over.Heading, over.Pitch));
                if (over.Course is { } course)
                {
                    velocity += compass.Level(course) * body.CircularSpeed(distance);
                }
            }
            else if (ship is { Over: null, OnGround: { } place })
            {
                pose = world.OnGround(place);
            }
            else
            {
                throw new InvalidDataException("it needs one of \"over\" and \"on_ground\"");
            }

            ShipId id = world.AddShip(built.Plan, new ShipState(new PlayerId(ship.Player), pose, velocity), ship.Flown);
            placed.Add(new PlacedShip(id, new ShipFit(ship.Loadout, built.Modules!), ship.Flown ? new FlyingShip(built) : null));
        });
        return new BuiltScene(placed, entries);
    }

    // A ship as her files make her today, and as she was left.
    private static PlacedShip Restore(Shipyard shipyard, SimWorld world, SavedShip ship)
    {
        ShipFit fit = ship.Read("fit", new ShipFit("", []));
        try
        {
            BuiltShip built = shipyard.Build(fit.Loadout, fit.Modules);
            ShipId id = world.RestoreShip(ship, built.Plan);
            FlyingShip? flying = null;
            if (ship.Flown)
            {
                flying = new FlyingShip(built);
                flying.Restore(ship);
            }
            return new PlacedShip(id, new ShipFit(fit.Loadout, built.Modules!), flying);
        }
        catch (Exception e) when (e is InvalidDataException or ArgumentException)
        {
            throw new InvalidDataException($"the saved {ship.Id} cannot be built from her files: {e.Message}", e);
        }
    }
}
