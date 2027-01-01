using Encke.Wire;

namespace Encke;

/// <summary>What a ship's instruments read at one moment.</summary>
public readonly record struct ShipReadings
{
    internal ShipReadings(in ShipData data, SimWorld world)
    {
        Body = world.BodyAt(data.Body);
        Clock = world.ClockBefore + data.Clock;
        Altitude = data.Altitude;
        Speed = data.Speed;
        VerticalSpeed = data.VerticalSpeed;
        Throttle = data.Throttle;
        EngineG = data.EngineG;
        PitchRate = data.PitchRate;
        YawRate = data.YawRate;
        RollRate = data.RollRate;
        Place = new Vec3(data.PlaceX, data.PlaceY, data.PlaceZ);
        Velocity = new Vec3(data.VelocityX, data.VelocityY, data.VelocityZ);
        BodyRadius = data.BodyRadius;
        BodyAir = data.BodyAir;
        BodyPull = data.BodyPull;
        Boost = data.Boost;
        Assist = data.Assist;
    }

    /// <summary>
    /// The star, planet or moon that pulls on her, whose sphere of influence she is in, or
    /// null in the field. What is about a body here is about this one.
    /// </summary>
    public CelestialBody? Body { get; init; }

    /// <summary>
    /// How long the planets have gone round in this universe, in seconds: the time to ask
    /// <see cref="CelestialBody.At"/> for.
    /// </summary>
    public double Clock { get; init; }

    /// <summary>Metres above the radius of the body that pulls on her. Terrain is not counted.</summary>
    public double Altitude { get; init; }

    /// <summary>Metres a second about the planet or moon that pulls on her, which does not count its own turning.</summary>
    public double Speed { get; init; }

    /// <summary>Metres a second away from that body; negative when falling toward it.</summary>
    public double VerticalSpeed { get; init; }

    /// <summary>The throttle lever, -1 (full astern, on the thrusters) to 1 (the main drive's full thrust).</summary>
    public double Throttle { get; init; }

    /// <summary>The acceleration that the engines give, in g (9.80665 m/s²), never negative. Gravity is not counted.</summary>
    public double EngineG { get; init; }

    /// <summary>Degrees a second, positive as the nose comes up.</summary>
    public double PitchRate { get; init; }

    /// <summary>Degrees a second, positive as the nose goes right.</summary>
    public double YawRate { get; init; }

    /// <summary>Degrees a second, positive as the right side goes down.</summary>
    public double RollRate { get; init; }

    /// <summary>Where she is from the centre of the planet or moon that pulls on her, in metres and the world's axes, +Y its north.</summary>
    public Vec3 Place { get; init; }

    /// <summary>How she moves about it, in metres a second and the same axes.</summary>
    public Vec3 Velocity { get; init; }

    /// <summary>Its radius, in metres.</summary>
    public double BodyRadius { get; init; }

    /// <summary>How high its atmosphere reaches over the radius, in metres; 0 if it has none.</summary>
    public double BodyAir { get; init; }

    /// <summary>Its gravitational parameter, in m³/s². 0 where nothing pulls, and then what is about that body is all 0.</summary>
    public double BodyPull { get; init; }

    /// <summary>The path she takes from here with her engines off, or null where nothing pulls. Worked out each time it is asked for.</summary>
    public Orbit? Orbit => Encke.Orbit.From(Place, Velocity, BodyPull);

    /// <summary>
    /// Where that path next goes into another body's sphere of influence, or null if it does
    /// not within one round. Worked out each time it is called, which takes a while: keep it
    /// for as long as the readings stay the same, and use <see cref="ShipInstruments.Held"/>.
    /// </summary>
    public Encounter? FindEncounter() => Body is null ? null : Encounter.Next(Body, Place, Velocity, Clock);

    /// <summary>Whether the main drive's full thrust is the boosted one.</summary>
    public bool Boost { get; init; }

    /// <summary>Whether flight assist is on: the stick asks for a turn rate, and let go it stops the turn.</summary>
    public bool Assist { get; init; }
}

/// <summary>
/// A ship's readings, twice: as they are, and as they were up to a tenth of a
/// second ago.
/// </summary>
/// <param name="Live">Now. For whatever moves: bars, needles, tapes.</param>
/// <param name="Held">
/// Taken ten times a second, for numbers. A number that changes every frame
/// cannot be read.
/// </param>
public readonly record struct ShipInstruments(ShipReadings Live, ShipReadings Held)
{
    internal ShipKnobs? Knobs { get; init; }
    internal ShipGauges? Gauges { get; init; }
    internal ShipId Ship { get; init; }

    /// <summary>One of the ship's gauges, or null if it has none of that name.</summary>
    /// <param name="name">Its name in the ship's plan, such as <c>power_draw</c>.</param>
    public Gauge? Gauge(string name) => Gauges?.Find(Ship, name);

    /// <summary>One of the ship's knobs, as it stands, or null if it has none of that name.</summary>
    /// <param name="name">Its name in the ship's plan, such as <c>battery</c>.</param>
    public Knob? Knob(string name) => Knobs?.Find(Ship, name);
}
