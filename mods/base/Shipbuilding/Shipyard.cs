using Encke.Base.Cooling;
using Encke.Base.Drive;
using Encke.Base.Flight;
using Encke.Base.Hull;
using Encke.Base.Ports;
using Encke.Base.Power;

namespace Encke.Base.Shipbuilding;

/// <summary>A ship put together from its files.</summary>
/// <param name="Plan">For the engine.</param>
/// <param name="Ports">What connects her modules and her systems.</param>
/// <param name="Limits">What its thrusters can do, and a main drive that is not simulated, or null for one without.</param>
/// <param name="Power">What its power system is like, or null for one without.</param>
/// <param name="Cooling">What its cooling is like, or null for one without.</param>
/// <param name="Torch">Its main drive, or null for one that is not simulated.</param>
/// <param name="Tanks">What that and the candles burn, or null for a ship without either.</param>
/// <param name="Candles">Its landing engines, or null for one without.</param>
/// <param name="Modules">What is in its slots, by their names.</param>
/// <param name="Actuators">What moves its parts by a switch, by their gauges, or null for none.</param>
public sealed record BuiltShip(
    ShipPlan Plan, ShipPorts Ports, FlightLimits? Limits, PowerFile? Power, CoolingFile? Cooling = null, TorchFile? Torch = null, TanksFile? Tanks = null,
    CandlesFile? Candles = null, OrderedDictionary<string, string>? Modules = null, OrderedDictionary<string, ActuatorFile>? Actuators = null)
{
    /// <summary>What the banks must keep between them to light the torch that is fitted, in joules, or 0 without one.</summary>
    public double RelightReserve => Torch?.LightEnergy ?? 0;

    /// <summary>
    /// What heating the candles leaves in each bank, in joules: two lights of the torch,
    /// over as many banks as lighting it takes at once. 0 without a torch.
    /// </summary>
    public double BankFloor => Torch is null || Power is null ? 0 : 2 * Torch.LightEnergy / Math.Ceiling(Torch.DriverPower / Power.Banks.MostOutput);
}

/// <summary>
/// Puts ships together: a kind of ship, and the modules a loadout puts in its
/// slots. The files may be any mod's, so every mistake names the file it is in.
/// </summary>
/// <param name="mod">The game's mod, to read files with.</param>
public sealed class Shipyard(ModContext mod)
{
    // What the modules bring, all together, as the slots are gone through.
    private sealed class Fitted
    {
        public double Mass;
        public (string Module, EnginesFile File)? Engines;
        public (string Module, TorchFile File)? Torch;
        public (string Module, CandlesFile File)? Candles;
        public readonly List<string> Gauges = [];
        public readonly ShipPorts Ports = new();

        // By the panel they go on.
        public readonly List<(string Panel, string Page)> Pages = [];
        public readonly List<(string Panel, string Knob)> PanelKnobs = [];
    }

    /// <summary>Builds a ship.</summary>
    /// <param name="loadout">Its loadout, such as <c>base:torchship</c> for <c>loadouts/torchship.json</c>, which says what kind of ship it is.</param>
    /// <param name="saved">
    /// What was in her slots when she was saved, by their names, or null for a new ship. It goes
    /// before the loadout's, unless the slot or the module is gone since, which the log says.
    /// </param>
    /// <exception cref="InvalidDataException">A file does not read, or they do not fit together.</exception>
    public BuiltShip Build(string loadout, OrderedDictionary<string, string>? saved = null)
    {
        string loadoutName = FileOf("loadouts", loadout);
        LoadoutFile fit = mod.ReadJson<LoadoutFile>(loadoutName);
        string shipName = FileOf("ships", fit.Ship);
        ShipFile ship = mod.ReadJson<ShipFile>(shipName);
        foreach ((string slot, string module) in saved ?? [])
        {
            if (StillFits(ship, slot, module))
            {
                fit.Modules[slot] = module;
            }
            else
            {
                mod.Log.Warn($"{module} no longer goes in the slot \"{slot}\" of {shipName}, where a saved ship had it; she has what {loadoutName} says");
            }
        }

        foreach (string slot in fit.Modules.Keys)
        {
            if (!ship.Slots.ContainsKey(slot))
            {
                throw new InvalidDataException($"{loadoutName}: {shipName} has no slot \"{slot}\"; it has {string.Join(", ", ship.Slots.Keys)}");
            }
        }
        if (!(ship.Mass > 0))
        {
            throw new InvalidDataException($"{shipName}: its mass must be over 0");
        }

        var models = new List<ShipModelPlan>();
        Dictionary<string, int> places = AddModels(shipName, ship.Models, default, models);
        int Model(string what, string name) => PlaceOf(shipName, what, name, places);

        List<KnobPlan> knobs = [.. (ship.Knobs ?? []).Select(k => PlanOf(k.Key, k.Value))];
        List<ShipGlowPlan> glows = [.. (ship.Glows ?? []).Select(g => PlanOf(g.Value, Model($"the glow \"{g.Key}\"", g.Value.Model)))];

        List<ShipMovePlan> moves = [.. (ship.Moves ?? []).SelectMany(m => PlansOf(shipName, m.Key, m.Value, Model($"the move \"{m.Key}\"", m.Value.Model)))];
        var plumes = new List<ShipPlumePlan>();

        // Each module, in the order of the ship's slots.
        var fitted = new Fitted { Mass = ship.Mass };
        if (ship.Cooling is not null)
        {
            // The hull's own, before any module's.
            CoolingSystem.AddPorts(fitted.Ports);
        }
        foreach ((string slotName, SlotFile slot) in ship.Slots)
        {
            if (!fit.Modules.TryGetValue(slotName, out string? moduleId))
            {
                throw new InvalidDataException($"{loadoutName}: nothing is in the slot \"{slotName}\"");
            }
            string moduleName = FileOf("modules", moduleId);
            ModuleFile module = mod.ReadJson<ModuleFile>(moduleName);
            if (module.Fits != slot.Fits)
            {
                throw new InvalidDataException($"{loadoutName}: {moduleName} fits \"{module.Fits}\", and the slot \"{slotName}\" takes \"{slot.Fits}\"");
            }
            if (!(module.Mass >= 0))
            {
                throw new InvalidDataException($"{moduleName}: its mass cannot be under 0");
            }
            if (slot.Panel is not null && ship.Displays?.GetValueOrDefault(slot.Panel) is not { Knobs: not null })
            {
                throw new InvalidDataException($"{shipName}: the slot \"{slotName}\" has the panel \"{slot.Panel}\", which is not a display with knobs");
            }

            fitted.Mass += module.Mass;
            AddEngines(fitted, loadoutName, moduleName, module);
            Dictionary<string, int> own = module.Models is { } parts ? AddModels(moduleName, parts, slot.At, models) : [];
            AddKnobs(fitted, moduleName, module, slot, knobs);
            AddPorts(fitted.Ports, moduleName, module.Ports, ship, knobs);
            fitted.Gauges.AddRange(module.Gauges ?? []);

            // What glows or moves is in a model of the module's own, or else in one of the ship's.
            int Either(string what, string model) => own.TryGetValue(model, out int place) ? place : PlaceOf(moduleName, what, model, places);
            glows.AddRange((module.Glows ?? []).Select(g => PlanOf(g.Value, Either($"the glow \"{g.Key}\"", g.Value.Model))));
            moves.AddRange((module.Moves ?? []).SelectMany(m => PlansOf(moduleName, m.Key, m.Value, Either($"the move \"{m.Key}\"", m.Value.Model))));
            plumes.AddRange((module.Plumes ?? []).Values.Select(p => PlanOf(p, slot.At)));
        }

        CheckSystems(shipName, ship, fitted, knobs);

        ShipDisplayPlan[] displays =
            [.. (ship.Displays ?? []).Select(d => PlanOf(d.Key, d.Value, Model($"the display \"{d.Key}\"", d.Value.Model), fitted))];
        ShipDomePlan[] domes = [.. (ship.Domes ?? []).Select(d => new ShipDomePlan(Model($"the dome \"{d.Key}\"", d.Value.Model), d.Value.Power))];
        int? pilot = ship.PilotModel is null ? null : Model("the pilot", ship.PilotModel);
        ShipLightPlan[] lights = ship.Lights is null ? [] : [.. ship.Lights.Values];
        string[] gauges =
        [
            .. ship.Power is null ? [] : PowerNames.Gauges, .. ship.Cooling is null ? [] : CoolingNames.Gauges, .. ship.Tanks is null ? [] : TankNames.Gauges,
            .. fitted.Torch is null ? [] : TorchNames.Gauges, .. fitted.Candles is null ? [] : CandleNames.Gauges, .. fitted.Ports.Gauges,
            .. fitted.Engines is null ? [] : PilotControls.Gauges, .. (ship.Actuators ?? []).Keys, .. ship.Gauges ?? [], .. fitted.Gauges,
        ];
        if (ship.Actuators is { } actuators)
        {
            In(shipName, () => Actuators.Check(actuators, knobs, gauges));
        }
        return new BuiltShip(
            new ShipPlan(fitted.Mass, ship.Luminance, models, ship.PilotEye, ship.Sensor, lights, displays, domes, knobs, pilot, gauges, glows, moves, plumes),
            fitted.Ports, fitted.Engines?.File.For(fitted.Mass), ship.Power, ship.Cooling, fitted.Torch?.File, ship.Tanks, fitted.Candles?.File, fit.Modules,
            ship.Actuators);
    }

    // Has a check name the file that what it finds is in.
    private static void In(string file, Action check)
    {
        try
        {
            check();
        }
        catch (InvalidDataException e)
        {
            throw new InvalidDataException($"{file}: {e.Message}", e);
        }
    }

    private bool StillFits(ShipFile ship, string slot, string module)
    {
        if (!ship.Slots.TryGetValue(slot, out SlotFile? there))
        {
            return false;
        }
        string file = FileOf("modules", module);
        try
        {
            mod.FindFile(file);
        }
        catch (InvalidDataException)
        {
            return false;
        }
        return mod.ReadJson<ModuleFile>(file).Fits == there.Fits;
    }

    /// <summary>The file that something's id names: <c>base:torchship</c> among ships is <c>base:ships/torchship.json</c>.</summary>
    /// <param name="folder">The folder for that kind of thing.</param>
    /// <param name="id">The id: a mod's, a colon, and the file's name without its ending.</param>
    /// <exception cref="InvalidDataException">It is not an id.</exception>
    public static string FileOf(string folder, string id)
    {
        // The mod always, though the game's own could do without: an id is the
        // same in whichever mod's file it stands.
        int colon = id.IndexOf(':');
        return colon > 0 && colon < id.Length - 1
            ? $"{id[..colon]}:{folder}/{id[(colon + 1)..]}.json"
            : throw new InvalidDataException($"\"{id}\" in {folder} is not an id such as base:torchship");
    }

    private static int PlaceOf(string file, string what, string model, Dictionary<string, int> places) => places.TryGetValue(model, out int place)
        ? place
        : throw new InvalidDataException($"{file}: {what} is in \"{model}\", which is not one of its models: {string.Join(", ", places.Keys)}");

    private static KnobPlan PlanOf(string name, KnobFile knob) => new(name, knob.Label, knob.Positions, knob.Start);

    private static ShipGlowPlan PlanOf(GlowFile glow, int model) => new(model, glow.Material, glow.Gauges, glow.Luminance, glow.Marker);

    private static ShipPlumePlan PlanOf(PlumeFile plume, Vec3 at) =>
        new(at + plume.At, plume.Along, plume.Radius, plume.Length, plume.Luminance, plume.Light, plume.Strength, plume.Neon, plume.Pulses);

    // One for each of its parts.
    private static IEnumerable<ShipMovePlan> PlansOf(string file, string name, MoveFile move, int model)
    {
        if (move.When.Length != 2 || move.To.Length != 2)
        {
            throw new InvalidDataException($"{file}: the move \"{name}\" needs two numbers in \"when\", and two in \"to\"");
        }
        if (move.With is { } with && with.Length != move.Parts.Length)
        {
            throw new InvalidDataException($"{file}: the move \"{name}\" has {move.Parts.Length} parts, and {with.Length} for them to go along with");
        }
        return move.Parts.Select((part, i) => new ShipMovePlan(model, part, move.Gauge, move.When[0], move.When[1], move.To[0], move.To[1], move.With?[i]));
    }

    // A display, with what the modules bring to it: their tabs first, in the order of the
    // slots, so that one another mod patches in does not become the first.
    private static ShipDisplayPlan PlanOf(string name, DisplayFile display, int model, Fitted fitted)
    {
        string[] pages = [.. fitted.Pages.Where(p => p.Panel == name).Select(p => p.Page), .. display.Pages ?? []];
        string[]? knobs = display.Knobs is null ? null : [.. display.Knobs, .. fitted.PanelKnobs.Where(k => k.Panel == name).Select(k => k.Knob)];
        // A panel whose tabs are all to come from modules is blank if none brings any.
        return new ShipDisplayPlan(name, model, display.Screen, display.Width, display.Height, display.Page ?? pages.FirstOrDefault(), knobs, display.Power,
            pages.Length > 0 ? pages : null);
    }

    // There is one of each on a ship.
    private static void AddEngines(Fitted fitted, string loadoutName, string moduleName, ModuleFile module)
    {
        (string, T)? One<T>((string, T)? before, T? file, string what) where T : class =>
            file is null ? before
            : before is null ? (moduleName, file)
            : throw new InvalidDataException($"{loadoutName}: two modules have {what}, and {moduleName} is the second");
        fitted.Engines = One(fitted.Engines, module.Flight, "engines");
        fitted.Torch = One(fitted.Torch, module.Torch, "a torch");
        fitted.Candles = One(fitted.Candles, module.Candles, "candles");
        if (module.Flight is { HalfTurnSeconds: not > 0 })
        {
            throw new InvalidDataException($"{moduleName}: half_turn_seconds must be over 0");
        }
    }

    private static void AddKnobs(Fitted fitted, string moduleName, ModuleFile module, SlotFile slot, List<KnobPlan> knobs)
    {
        foreach ((string name, KnobFile knob) in module.Knobs ?? [])
        {
            if (knobs.Any(k => k.Name == name))
            {
                throw new InvalidDataException($"{moduleName}: the ship has a knob \"{name}\" already, its own or another module's");
            }
            knobs.Add(PlanOf(name, knob));
            if (slot.Panel is not null)
            {
                fitted.PanelKnobs.Add((slot.Panel, name));
            }
        }
        foreach (string page in module.Pages ?? [])
        {
            fitted.Pages.Add((slot.Panel ?? throw new InvalidDataException($"{moduleName}: its slot has no panel for the page \"{page}\""), page));
        }
    }

    // Each needs the ship's system at its other end.
    private static void AddPorts(ShipPorts all, string moduleName, PortsFile? ports, ShipFile ship, List<KnobPlan> knobs)
    {
        void Add<T>(string kind, OrderedDictionary<string, T>? from, OrderedDictionary<string, T> to, bool there, Action<string, T>? check = null)
        {
            foreach ((string name, T port) in from ?? [])
            {
                if (!there)
                {
                    throw new InvalidDataException($"{moduleName}: its port \"{name}\" needs {kind}, and the ship has none");
                }
                check?.Invoke(name, port);
                if (!to.TryAdd(name, port))
                {
                    throw new InvalidDataException($"{moduleName}: the ship has a port \"{name}\" for {kind} already, her own or another module's");
                }
            }
        }
        Add("power", ports?.Power, all.Power, ship.Power is not null, (name, port) =>
        {
            if (port.Breaker is not null && !knobs.Any(k => k.Name == port.Breaker))
            {
                throw new InvalidDataException($"{moduleName}: the breaker of its port \"{name}\" is \"{port.Breaker}\", and there is no such knob");
            }
            IReadOnlyList<string> positions = knobs.FirstOrDefault(k => k.Name == port.Breaker)?.Positions ?? [];
            if (port.Bus is null && !positions.SequenceEqual(PowerNames.Connector) && !positions.SequenceEqual(PowerNames.Selector))
            {
                throw new InvalidDataException(
                    $"{moduleName}: its port \"{name}\" names no bus, so it needs a breaker with the positions {string.Join(", ", PowerNames.Connector)}, or the first three");
            }
        });
        Add("cooling", ports?.Heat, all.Heat, ship.Cooling is not null, (name, port) =>
        {
            if (!(port.MostHeld > 0))
            {
                throw new InvalidDataException($"{moduleName}: the most_held of its port \"{name}\" must be over 0");
            }
        });
        Add("tanks", ports?.Propellant, all.Propellant, ship.Tanks is not null);
    }

    // Once the whole ship is known. Each mistake names the file it is in: a system's are
    // the ship's, and an engine's its module's.
    private static void CheckSystems(string shipName, ShipFile ship, Fitted fitted, List<KnobPlan> knobs)
    {
        if (ship.Power is { } power)
        {
            In(shipName, () => PowerSystem.Check(power, knobs));
        }
        if (ship.Cooling is { } cooling)
        {
            In(shipName, () => CoolingSystem.Check(cooling, ship.Power, knobs));
        }
        if (ship.Tanks is { } tanks)
        {
            In(shipName, () => ShipTanks.Check(tanks, fitted.Mass));
        }
        if (fitted.Torch is { } torch)
        {
            if (fitted.Engines is { File: not { DriveG: 0, BoostG: 0 } } engines)
            {
                throw new InvalidDataException($"{engines.Module}: beside the torch of {torch.Module} it must be without drive_g and boost_g, since that says itself what it gives");
            }
            In($"{shipName} with {torch.Module}", () => TorchSystem.Check(torch.File, fitted.Ports, knobs));
        }
        if (fitted.Candles is { } candles)
        {
            In($"{shipName} with {candles.Module}", () => CandleSystem.Check(candles.File, fitted.Ports, knobs));
        }
    }

    // The models of the file `from`, whose mod's own files they name, `at` a
    // place in the ship. Returns where each came in the ship's list.
    private Dictionary<string, int> AddModels(string from, OrderedDictionary<string, ModelFile> parts, Vec3 at, List<ShipModelPlan> models)
    {
        var places = new Dictionary<string, int>();
        string owner = from[..from.IndexOf(':')];
        foreach ((string name, ModelFile model) in parts)
        {
            int? on = null;
            if (model.On is not null)
            {
                on = places.TryGetValue(model.On, out int place)
                    ? place
                    : throw new InvalidDataException($"{from}: \"{name}\" is on \"{model.On}\", which is not a model before it");
            }
            places.Add(name, models.Count);

            string file = model.File.Contains(':') ? model.File : $"{owner}:{model.File}";
            models.Add(new ShipModelPlan(mod.FindFile(file), model.Indoors, model.Collider, at, on, model.Node));
        }
        return places;
    }
}
