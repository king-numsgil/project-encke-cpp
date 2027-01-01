namespace Encke.Base.Hull;

/// <summary>What moves some of a ship's parts by a switch, as it is written under <c>actuators</c> in the ship's file.</summary>
/// <param name="Knob">The switch: at its first position the gauge goes to 0, and at any other to 1.</param>
/// <param name="Seconds">How long that takes, from one end to the other.</param>
/// <param name="Power">The knobs and gauges that must all be on for it to move, or none for one that always can.</param>
public sealed record ActuatorFile(string Knob, double Seconds, string[]? Power = null);

/// <summary>
/// The parts of a ship that move by a switch: her legs, her fins, the pilot's seat. Each
/// actuator has one gauge, 0 at one end and 1 at the other. Which parts go by that, and how far,
/// is in the ship's file, under <c>moves</c>.
/// </summary>
/// <remarks>
/// The gauge is all there is to know of one, and a save has every gauge. So this has no state
/// of its own to write down: it goes on from wherever the gauge stands.
/// </remarks>
public sealed class Actuators
{
    private sealed class Actuator(string name, ActuatorFile file)
    {
        public readonly string Name = name;
        public readonly ActuatorFile File = file;
        public Knob Knob = null!;
        public Gauge Gauge = null!;
        public Func<bool>[] Power = [];
    }

    private readonly Actuator[] _actuators;
    private bool _restored;
    private bool _found;

    /// <summary>As the game begins, each where its switch has it.</summary>
    /// <param name="files">What they are like, each by the name of its gauge, checked by <see cref="Check"/>.</param>
    public Actuators(IReadOnlyDictionary<string, ActuatorFile> files) => _actuators = [.. files.Select(f => new Actuator(f.Key, f.Value))];

    /// <summary>Whether a ship's file makes sense.</summary>
    /// <param name="files">Its actuators.</param>
    /// <param name="knobs">All of its knobs.</param>
    /// <param name="gauges">All of its gauges.</param>
    /// <exception cref="InvalidDataException">It does not.</exception>
    public static void Check(IReadOnlyDictionary<string, ActuatorFile> files, IReadOnlyList<KnobPlan> knobs, IReadOnlyList<string> gauges)
    {
        foreach ((string name, ActuatorFile file) in files)
        {
            if (!(file.Seconds > 0))
            {
                throw new InvalidDataException($"the actuator \"{name}\" needs seconds over 0");
            }
            if (!knobs.Any(k => k.Name == file.Knob))
            {
                throw new InvalidDataException($"the actuator \"{name}\" goes by the knob \"{file.Knob}\", which the ship does not have");
            }
            foreach (string power in file.Power ?? [])
            {
                if (!knobs.Any(k => k.Name == power) && !gauges.Contains(power))
                {
                    throw new InvalidDataException($"the actuator \"{name}\" needs the knob or gauge \"{power}\", which the ship does not have");
                }
            }
        }
    }

    /// <summary>Goes on from a save, whose gauges say where each one was, perhaps on its way.</summary>
    public void Restore() => _restored = true;

    /// <summary>Moves them, every step: ten times a second, as the other systems go, would be seen.</summary>
    /// <param name="ship">The same ship every time.</param>
    /// <param name="seconds">How long the step is.</param>
    public void Step(SimShip ship, double seconds)
    {
        if (!_found)
        {
            // Out of the way of every other step: its lambda makes garbage as it is called.
            _found = true;
            Find(ship);
        }
        foreach (Actuator actuator in _actuators)
        {
            double wanted = actuator.Knob.IsOn ? 1 : 0;
            double at = actuator.Gauge.Value;
            // Setting a gauge to what it reads already is nothing anyone hears of, but
            // looking it up by name takes time.
            if (at == wanted || !Array.TrueForAll(actuator.Power, on => on()))
            {
                continue;
            }
            double most = seconds / actuator.File.Seconds;
            ship.SetGauge(actuator.Name, Math.Abs(wanted - at) <= most ? wanted : at + Math.CopySign(most, wanted - at));
        }
    }

    // Their knobs and gauges, the first time. There, or Check would have stopped the game.
    private void Find(SimShip ship)
    {
        foreach (Actuator actuator in _actuators)
        {
            actuator.Knob = ship.Knob(actuator.File.Knob)!;
            actuator.Gauge = ship.Gauge(actuator.Name)!;
            actuator.Power = [.. (actuator.File.Power ?? []).Select(name => On(ship, name))];
            if (!_restored)
            {
                ship.SetGauge(actuator.Name, actuator.Knob.IsOn ? 1 : 0);
            }
        }
    }

    private static Func<bool> On(SimShip ship, string name)
    {
        if (ship.Knob(name) is { } knob)
        {
            return () => knob.IsOn;
        }
        Gauge gauge = ship.Gauge(name)!;
        return () => gauge.Value > 0;
    }
}
