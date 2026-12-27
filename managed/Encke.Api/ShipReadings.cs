using Encke.Wire;

namespace Encke;

/// <summary>What a ship's instruments read at one moment.</summary>
public readonly record struct ShipReadings
{
    internal ShipReadings(in ShipData data)
    {
        Altitude = data.Altitude;
        Speed = data.Speed;
        VerticalSpeed = data.VerticalSpeed;
        Throttle = data.Throttle;
        EngineG = data.EngineG;
        PitchRate = data.PitchRate;
        YawRate = data.YawRate;
        RollRate = data.RollRate;
        Boost = data.Boost;
        Assist = data.Assist;
    }

    /// <summary>Metres above the radius of the nearest planet or moon. Terrain is not counted.</summary>
    public double Altitude { get; init; }

    /// <summary>Metres a second, against the world: there is no other frame to choose yet.</summary>
    public double Speed { get; init; }

    /// <summary>Metres a second away from the nearest planet or moon; negative when falling toward it.</summary>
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
