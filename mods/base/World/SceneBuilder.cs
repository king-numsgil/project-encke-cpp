using Encke.Base.Cooling;
using Encke.Base.Drive;
using Encke.Base.Flight;
using Encke.Base.Power;
using Encke.Base.Shipbuilding;

namespace Encke.Base.World;

/// <summary>A ship of the scene that flies, as the rules have it.</summary>
/// <param name="Limits">What its engines can do.</param>
/// <param name="Power">Its power system, or null for one that needs none.</param>
/// <param name="Cooling">Its cooling, or null for one whose torch stays cool.</param>
/// <param name="Torch">Its main drive, or null for one that asks for nothing.</param>
/// <param name="Candles">Its landing engines, or null for one without. A ship with candles has a torch.</param>
public sealed record FlyingShip(FlightLimits Limits, PowerSystem? Power, CoolingSystem? Cooling, TorchSystem? Torch, CandleSystem? Candles);

/// <summary>Puts a scene's file in the world.</summary>
public static class SceneBuilder
{
    /// <summary>Builds the scene the game starts in.</summary>
    /// <param name="mod">The game's mod, to read files with.</param>
    /// <param name="world">Where to build it.</param>
    /// <returns>Each ship that flies, by its id.</returns>
    /// <exception cref="InvalidDataException">A file does not read, or makes no sense; the message says which and why.</exception>
    public static Dictionary<ShipId, FlyingShip> Build(ModContext mod, SimWorld world)
    {
        string file = $"scenes/{world.Scene}.json";
        SceneFile scene = mod.ReadJson<SceneFile>(file);
        var shipyard = new Shipyard(mod);
        var bodies = new Dictionary<string, BodyPlan>();
        var flying = new Dictionary<ShipId, FlyingShip>();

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
            world.AddBody(plan);
            bodies.Add(name, plan);
        });
        Each("stars", scene.Stars, (_, star) => world.AddStar(new StarPlan(Place(star.At, star.Around), star.LuminousIntensity, star.Colour)));
        Each("ships", scene.Ships, (_, ship) =>
        {
            BuiltShip built = shipyard.Build(ship.Loadout);
            if (ship.Flown && built.Limits is null)
            {
                throw new InvalidDataException($"{ship.Loadout} has no engines to fly on");
            }

            Pose pose;
            if (ship is { Over: { } over, OnGround: null })
            {
                BodyPlan body = Body(over.Body);
                var compass = new Compass(over.Latitude, over.Longitude);
                pose = new Pose(body.Position + compass.Up * (body.Radius + over.Altitude), compass.Facing(over.Heading, over.Pitch));
            }
            else if (ship is { Over: null, OnGround: { } place })
            {
                pose = world.OnGround(place);
            }
            else
            {
                throw new InvalidDataException("it needs one of \"over\" and \"on_ground\"");
            }

            ShipId id = world.AddShip(built.Plan, new ShipState(new PlayerId(ship.Player), pose, ship.Velocity), ship.Flown);
            if (ship.Flown && built.Limits is not null)
            {
                // One set of tanks, which both engines burn from.
                ShipTanks? tanks = built.Tanks is null ? null : new ShipTanks(built.Tanks, built.Plan.Mass);
                flying.Add(id, new FlyingShip(built.Limits,
                    built.Power is null ? null : new PowerSystem(built.Power), built.Cooling is null ? null : new CoolingSystem(built.Cooling),
                    built.Torch is null || tanks is null ? null : new TorchSystem(built.Torch, tanks),
                    built.Candles is null || tanks is null ? null : new CandleSystem(built.Candles, tanks)));
            }
        });
        return flying;
    }
}
