using Encke.Base.Cooling;
using Encke.Base.Drive;
using Encke.Base.Flight;
using Encke.Base.Hull;
using Encke.Base.Ports;
using Encke.Base.Power;

namespace Encke.Base.Shipbuilding;

// How ships are written in JSON, a type for each kind of file. The files of the
// torchship, in ships/, modules/ and loadouts/, say what each key is for.

/// <summary>
/// A kind of ship, in <c>ships/</c>: a hull with its decks laid out, which
/// nobody changes, and the slots its owner equips.
/// </summary>
/// <param name="Name">For people.</param>
/// <param name="Mass">In kilograms, without what is in its slots.</param>
/// <param name="Luminance">How bright its glowing parts are at a strength of 1, in candela a square metre.</param>
/// <param name="Models">What it is made from, by a name of its own; the hull itself first.</param>
/// <param name="Slots">Where its modules go, by the slot's name.</param>
/// <param name="PilotEye">Where the pilot's eyes are, in the ship's frame.</param>
/// <param name="Sensor">What its view domes show.</param>
/// <param name="Lights">Its lamps, by a name of their own, or none.</param>
/// <param name="Displays">Its displays and panels, by a name of their own, or none.</param>
/// <param name="Domes">Its view domes that can be switched off, by a name of their own, or none.</param>
/// <param name="Knobs">Its switches and the like, by a name of their own, or none. Its modules bring theirs.</param>
/// <param name="PilotModel">The model that is the pilot's seat, by its name, whose displays the pilot can touch.</param>
/// <param name="Power">Its power system, or none for one whose engines and displays ask for nothing.</param>
/// <param name="Gauges">Gauges besides its own systems', by name, which other mods' systems set, or none.</param>
/// <param name="Cooling">What cools its torch, or none for one that stays cool. It needs power.</param>
/// <param name="Glows">Its materials that glow by how hot they are, by a name of their own, or none.</param>
/// <param name="Tanks">What its torch burns, or none for a ship whose engines do not run dry.</param>
/// <param name="Actuators">What moves its parts by a switch, each by the name of its gauge, which is 0 at one end and 1 at the other, or none.</param>
/// <param name="Moves">Its parts that move, by a name of their own, or none.</param>
public sealed record ShipFile(
    string Name, double Mass, double Luminance, OrderedDictionary<string, ModelFile> Models,
    OrderedDictionary<string, SlotFile> Slots, ViewpointPlan? PilotEye = null, ViewpointPlan? Sensor = null,
    OrderedDictionary<string, ShipLightPlan>? Lights = null, OrderedDictionary<string, DisplayFile>? Displays = null,
    OrderedDictionary<string, DomeFile>? Domes = null, OrderedDictionary<string, KnobFile>? Knobs = null, string? PilotModel = null,
    PowerFile? Power = null, string[]? Gauges = null, CoolingFile? Cooling = null, OrderedDictionary<string, GlowFile>? Glows = null,
    TanksFile? Tanks = null, OrderedDictionary<string, ActuatorFile>? Actuators = null, OrderedDictionary<string, MoveFile>? Moves = null);

/// <summary>Parts of a model that move as one, by a gauge.</summary>
/// <param name="Model">Which model they are in, by its name in the ship's file.</param>
/// <param name="Parts">Their nodes' names in the model's file, which gives each its joint.</param>
/// <param name="Gauge">The gauge that says where they are.</param>
/// <param name="When">What it reads at the two ends of the movement, going up. They stay still outside that.</param>
/// <param name="To">Where they are at those two: metres or degrees along or about the joint's axis, from how the model was exported.</param>
/// <param name="With">For each of the parts, another beside it that it goes along with, or none for parts that go by themselves.</param>
public sealed record MoveFile(string Model, string[] Parts, string Gauge, double[] When, double[] To, string[]? With = null);

/// <summary>What an engine blows out. The gauges are the engine's own.</summary>
/// <param name="At">The middle of the nozzle's end, in metres from where the slot has the module.</param>
/// <param name="Along">The direction it blows in, in the ship's frame.</param>
/// <param name="Radius">The nozzle's at its end, in metres.</param>
/// <param name="Length">How long it is at a strength of 1, in metres.</param>
/// <param name="Luminance">How bright it is there, in candela a square metre.</param>
/// <param name="Light">The light it gives there, in candela.</param>
/// <param name="Strength">The gauge that says how strong it is, 1 at full.</param>
/// <param name="Neon">The gauge that says how much of its colour is neon's, 0 to 1, or none.</param>
/// <param name="Pulses">The gauge that says how many times a second it pulses, or none for a steady one.</param>
public sealed record PlumeFile(
    Vec3 At, Vec3 Along, double Radius, double Length, double Luminance, double Light, string Strength, string? Neon = null, string? Pulses = null);

/// <summary>A material that glows by how hot it is. Its emission map in the model's file is a mask over that.</summary>
/// <param name="Model">Which model it is in, by its name in the ship's file.</param>
/// <param name="Material">The material's name in the model's file.</param>
/// <param name="Gauges">One gauge in kelvin for all of it, or four, for the quarters around the ship at +X -Z, -X -Z, -X +Z and +X +Z.</param>
/// <param name="Luminance">In candela a square metre, at 1834 K. At 2000 K it is twice that.</param>
/// <param name="Marker">A node of that model that asks for another there: the material is in that one, and only this copy glows. None for the model's own.</param>
public sealed record GlowFile(string Model, string Material, string[] Gauges, double Luminance, string? Marker = null);

/// <summary>A view dome that can be switched off.</summary>
/// <param name="Model">Which model it is in, by its name in the ship's file.</param>
/// <param name="Power">The knobs and gauges that must all be on for it to be lit.</param>
public sealed record DomeFile(string Model, string[] Power);

/// <summary>A switch, or something else with a few positions to be set to.</summary>
/// <param name="Label">What a panel writes beside it.</param>
/// <param name="Positions">Their names, two at least. The first is off.</param>
/// <param name="Start">The one it is in as the game begins.</param>
public sealed record KnobFile(string Label, string[] Positions, string Start);

/// <summary>A screen of one of the ship's models that shows pages.</summary>
/// <param name="Model">Which model, by its name in the ship's file.</param>
/// <param name="Screen">The screen's name in the model's file.</param>
/// <param name="Width">In metres.</param>
/// <param name="Height">In metres.</param>
/// <param name="Page">What it shows as the game begins, such as <c>base:flight</c>, or nothing.</param>
/// <param name="Knobs">Makes it a panel, for these knobs.</param>
/// <param name="Power">The knobs and gauges that must all be on for it to be lit, or none for one that always is.</param>
/// <param name="Pages">
/// The pages a panel has tabs for, <paramref name="Page"/> among them, or none for a panel
/// without tabs. Those that modules bring come before them. Without a
/// <paramref name="Page"/>, it starts with the first.
/// </param>
public sealed record DisplayFile(
    string Model, string Screen, double Width, double Height, string? Page = null, string[]? Knobs = null, string[]? Power = null,
    string[]? Pages = null);

/// <summary>
/// A place for a module: for a piece of equipment, or, on a hull that has one,
/// for a whole mission deck.
/// </summary>
/// <param name="Fits">Which modules go in it: those that say the same.</param>
/// <param name="At">Where the module's origin goes, in metres and the ship's frame.</param>
/// <param name="Panel">The panel that the module's knobs and pages go on, by its name among the ship's displays, or none for a slot without.</param>
public sealed record SlotFile(string Fits, Vec3 At, string? Panel = null);

/// <summary>What goes in a slot, in <c>modules/</c>.</summary>
/// <param name="Name">For people.</param>
/// <param name="Fits">Which slots it goes in: those that say the same.</param>
/// <param name="Mass">In kilograms, or 0 for one whose mass is counted in the ship's.</param>
/// <param name="Models">What it is made from, by a name of its own, or none for one that is part of the ship's own models.</param>
/// <param name="Flight">What its thrusters can do, if it has any, and a main drive that asks for nothing. Exactly one module of a ship that flies has it.</param>
/// <param name="Torch">A main drive that is simulated, if it is one. It needs ports of every kind.</param>
/// <param name="Candles">Landing engines, if it has any. They need ports for power and propellant.</param>
/// <param name="Knobs">The switches it brings, by a name that no other of the ship has, or none.</param>
/// <param name="Gauges">Gauges besides its engines', by name, which a mod's system sets, or none.</param>
/// <param name="Glows">Its materials that glow by how hot they are, in its own models or the ship's, or none.</param>
/// <param name="Pages">The pages it brings, each a tab on the panel of its slot, or none.</param>
/// <param name="Ports">What it takes from the ship and gives her, or none.</param>
/// <param name="Moves">The parts it moves, in its own models or the ship's, or none.</param>
/// <param name="Plumes">What its engines blow out, by a name of their own, or none.</param>
public sealed record ModuleFile(
    string Name, string Fits, double Mass, OrderedDictionary<string, ModelFile>? Models = null, EnginesFile? Flight = null, TorchFile? Torch = null,
    CandlesFile? Candles = null, OrderedDictionary<string, KnobFile>? Knobs = null, string[]? Gauges = null,
    OrderedDictionary<string, GlowFile>? Glows = null, string[]? Pages = null, PortsFile? Ports = null,
    OrderedDictionary<string, MoveFile>? Moves = null, OrderedDictionary<string, PlumeFile>? Plumes = null);

/// <summary>A glTF file that a ship or a module is made from.</summary>
/// <param name="File">The file: the mod's own, or another's with its id before it.</param>
/// <param name="Indoors">Whether it is inside the hull, out of the light.</param>
/// <param name="Collider">How what is aboard collides with it.</param>
/// <param name="On">The model beside it that it is attached to, an earlier one, if any.</param>
/// <param name="Node">The node of that model it goes at.</param>
public sealed record ModelFile(string File, bool Indoors, ModelCollider Collider, string? On = null, string? Node = null);

/// <summary>What a module's engines can do.</summary>
/// <param name="RcsStationNewtons">The push of one of the two RCS stations.</param>
/// <param name="HalfTurnSeconds">The time that half a turn takes, from rest to rest.</param>
/// <param name="DriveG">The main drive's full thrust, in g, if it asks for nothing. Left out beside a torch.</param>
/// <param name="BoostG">The same while boosted.</param>
public sealed record EnginesFile(double RcsStationNewtons, double HalfTurnSeconds, double DriveG = 0, double BoostG = 0)
{
    /// <summary>What they can do for a ship of a given mass.</summary>
    /// <param name="mass">In kilograms.</param>
    public FlightLimits For(double mass) => new(DriveG, BoostG, RcsStationNewtons, mass, HalfTurnSeconds);
}

/// <summary>What a ship is equipped with, in <c>loadouts/</c>.</summary>
/// <param name="Ship">The kind of ship it is for, such as <c>base:torchship</c>.</param>
/// <param name="Modules">A module for every slot, by the slot's name.</param>
public sealed record LoadoutFile(string Ship, OrderedDictionary<string, string> Modules);
