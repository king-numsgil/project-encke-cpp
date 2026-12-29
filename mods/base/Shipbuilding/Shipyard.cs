using Encke.Base.Cooling;
using Encke.Base.Drive;
using Encke.Base.Flight;
using Encke.Base.Power;

namespace Encke.Base.Shipbuilding;

/// <summary>A ship put together from its files.</summary>
/// <param name="Plan">For the engine.</param>
/// <param name="Limits">What its engines can do, or null for one without.</param>
/// <param name="Power">What its power system is like, or null for one without.</param>
/// <param name="Cooling">What its cooling is like, or null for one without.</param>
/// <param name="Torch">Its main drive, or null for one that is not simulated.</param>
/// <param name="Tanks">What that burns. A ship with a torch has them.</param>
/// <param name="Candles">Its landing engines, or null for one without. A ship with candles has a torch.</param>
public sealed record BuiltShip(
    ShipPlan Plan, FlightLimits? Limits, PowerFile? Power, CoolingFile? Cooling = null, TorchFile? Torch = null, TanksFile? Tanks = null,
    CandlesFile? Candles = null);

/// <summary>
/// Puts ships together: a kind of ship, and the modules a loadout puts in its
/// slots. The files may be any mod's, so every mistake names the file it is in.
/// </summary>
/// <param name="mod">The game's mod, to read files with.</param>
public sealed class Shipyard(ModContext mod)
{
    /// <summary>Builds a ship.</summary>
    /// <param name="loadout">Its loadout, such as <c>base:torchship</c> for <c>loadouts/torchship.json</c>, which says what kind of ship it is.</param>
    /// <exception cref="InvalidDataException">A file does not read, or they do not fit together.</exception>
    public BuiltShip Build(string loadout)
    {
        string loadoutName = FileOf("loadouts", loadout);
        LoadoutFile fit = mod.ReadJson<LoadoutFile>(loadoutName);
        string shipName = FileOf("ships", fit.Ship);
        ShipFile ship = mod.ReadJson<ShipFile>(shipName);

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

        double mass = ship.Mass;
        EnginesFile? engines = null;
        (string Module, TorchFile File)? torch = null;
        (string Module, CandlesFile File)? candles = null;
        var models = new List<ShipModelPlan>();
        Dictionary<string, int> places = AddModels(shipName, ship.Models, default, models);
        int Model(string what, string name) => places.TryGetValue(name, out int place)
            ? place
            : throw new InvalidDataException($"{shipName}: {what} is in \"{name}\", which is not one of its models: {string.Join(", ", places.Keys)}");
        ShipDisplayPlan[] displays = [.. (ship.Displays ?? []).Select(d => new ShipDisplayPlan(
            d.Key, Model($"the display \"{d.Key}\"", d.Value.Model), d.Value.Screen, d.Value.Width, d.Value.Height, d.Value.Page, d.Value.Knobs, d.Value.Power,
            d.Value.Pages))];
        ShipDomePlan[] domes = [.. (ship.Domes ?? []).Select(d => new ShipDomePlan(Model($"the dome \"{d.Key}\"", d.Value.Model), d.Value.Power))];
        KnobPlan[] knobs = [.. (ship.Knobs ?? []).Select(k => new KnobPlan(k.Key, k.Value.Label, k.Value.Positions, k.Value.Start))];
        ShipGlowPlan[] glows = [.. (ship.Glows ?? []).Select(g => new ShipGlowPlan(Model($"the glow \"{g.Key}\"", g.Value.Model), g.Value.Material, g.Value.Gauges, g.Value.Luminance, g.Value.Marker))];
        try
        {
            if (ship.Power is not null)
            {
                PowerSystem.Check(ship.Power, knobs);
            }
            if (ship.Cooling is not null)
            {
                if (ship.Power is null)
                {
                    throw new InvalidDataException("its cooling needs power, and it has none");
                }
                CoolingSystem.Check(ship.Cooling, knobs);
            }
        }
        catch (InvalidDataException e)
        {
            throw new InvalidDataException($"{shipName}: {e.Message}", e);
        }
        int? pilot = ship.PilotModel is null ? null : Model("the pilot", ship.PilotModel);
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

            mass += module.Mass;
            if (module.Models is { } parts)
            {
                AddModels(moduleName, parts, slot.At, models);
            }
            if (module.Flight is { } flight)
            {
                if (engines is not null)
                {
                    throw new InvalidDataException($"{loadoutName}: two modules have engines, and {moduleName} is the second");
                }
                if (!(flight.HalfTurnSeconds > 0))
                {
                    throw new InvalidDataException($"{moduleName}: half_turn_seconds must be over 0");
                }
                engines = flight;
            }
            if (module.Torch is not null)
            {
                if (module.Flight is not { DriveG: 0, BoostG: 0 })
                {
                    throw new InvalidDataException($"{moduleName}: a torch needs \"flight\" beside it, without drive_g and boost_g, since it says itself what it gives");
                }
                torch = (moduleName, module.Torch);
            }
            if (module.Candles is not null)
            {
                if (candles is not null)
                {
                    throw new InvalidDataException($"{loadoutName}: two modules have candles, and {moduleName} is the second");
                }
                candles = (moduleName, module.Candles);
            }
        }
        if (torch is { } fitted)
        {
            // Once the whole ship's mass is known.
            try
            {
                TorchSystem.Check(fitted.File, ship.Tanks, ship.Power, mass, knobs);
            }
            catch (InvalidDataException e)
            {
                throw new InvalidDataException($"{shipName} with {fitted.Module}: {e.Message}", e);
            }
        }
        if (candles is { } landing)
        {
            try
            {
                CandleSystem.Check(landing.File, torch?.File, knobs);
            }
            catch (InvalidDataException e)
            {
                throw new InvalidDataException($"{shipName} with {landing.Module}: {e.Message}", e);
            }
        }
        ShipLightPlan[] lights = ship.Lights is null ? [] : [.. ship.Lights.Values];
        string[] gauges =
        [
            .. ship.Power is null ? [] : PowerNames.Gauges, .. ship.Cooling is null ? [] : CoolingNames.Gauges, .. torch is null ? [] : TorchNames.Gauges,
            .. candles is null ? [] : CandleNames.Gauges, .. ship.Gauges ?? [],
        ];
        return new BuiltShip(
            new ShipPlan(mass, ship.Luminance, models, ship.PilotEye, ship.Sensor, lights, displays, domes, knobs, pilot, gauges, glows),
            engines?.For(mass), ship.Power, ship.Cooling, torch?.File, ship.Tanks, candles?.File);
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
