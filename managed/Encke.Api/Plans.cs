namespace Encke;

// What SimWorld puts in the world. These are the engine's terms. How a ship or a
// scene is written in JSON is the game's business: mods/base/Shipbuilding and
// mods/base/World.

/// <summary>A place and a facing in the world's axes.</summary>
/// <param name="Position">In metres, from the centre of a body or in the world's frame, as is said wherever one is used.</param>
/// <param name="Rotation">From the thing's own frame into the world's.</param>
public readonly record struct Pose(Vec3 Position, Quat Rotation);

/// <summary>A star. It lights everything and is not drawn itself.</summary>
/// <param name="Position">Where, in metres and the world's frame.</param>
/// <param name="LuminousIntensity">How bright, in candela. The Sun has 2.98e27.</param>
/// <param name="Colour">The colour of its light, linear red, green and blue. White is 1, 1, 1.</param>
/// <param name="Radius">In metres. For its pull; 0 for a star without one.</param>
/// <param name="SurfaceGravity">Its pull at the radius, in metres a second squared. What goes round it needs it.</param>
public sealed record StarPlan(Vec3 Position, double LuminousIntensity, Vec3 Colour, double Radius = 0, double SurfaceGravity = 0);

/// <summary>
/// The ellipse that a planet or a moon goes round, by the numbers that astronomers use. Angles
/// are in degrees. From the node on they are in the orbit's plane and grow the way it goes round.
/// </summary>
/// <param name="Around">What it goes round, which must pull.</param>
/// <param name="HalfAxis">Half the long way across, in metres: between its lowest and its highest.</param>
/// <param name="Eccentricity">0 for a circle, to under 1.</param>
/// <param name="Inclination">How far its plane is tilted from that of the world's X and Z, which is the Earth's equator.</param>
/// <param name="Node">Where it crosses that plane northward: degrees east of the world's +X, toward its -Z.</param>
/// <param name="Periapsis">Where its lowest point is, from the node.</param>
/// <param name="Start">Where it is as a new game begins, from the node.</param>
public sealed record OrbitPlan(
    CelestialBody Around, double HalfAxis, double Eccentricity, double Inclination, double Node, double Periapsis, double Start);

/// <summary>A planet or a moon: a sphere of one colour.</summary>
/// <param name="Position">Its centre, in metres and the world's frame. Unused with an <paramref name="Orbit"/>.</param>
/// <param name="Radius">In metres.</param>
/// <param name="SurfaceGravity">Its pull at the radius, in metres a second squared, falling off with the square of the distance. 0 pulls on nothing.</param>
/// <param name="Colour">sRGB red, green and blue, 0 to 1.</param>
/// <param name="Roughness">0 for a mirror to 1 for chalk.</param>
/// <param name="SkyFill">
/// The light from above that something in the shade near it gets, as a part of
/// what comes up off the ground: a stand-in for light bounced between things.
/// </param>
/// <param name="Segments">How many flat pieces go around its equator, 8 to 4096. The horizon of a planet seen from low orbit wants 512, a far moon 48.</param>
/// <param name="Atmosphere">Its air, or null for none.</param>
/// <param name="Orbit">What it goes round, or null for one that stands still. One that pulls on nothing cannot have an orbit.</param>
public sealed record BodyPlan(
    Vec3 Position, double Radius, double SurfaceGravity, Vec3 Colour, double Roughness, double SkyFill, int Segments,
    AtmospherePlan? Atmosphere = null, OrbitPlan? Orbit = null);

/// <summary>
/// The air over a body, after Hillaire's 2020 model. Distances are in metres and
/// coefficients per metre, each for red, green and blue.
/// </summary>
/// <param name="Height">Its top, over the body's radius.</param>
/// <param name="RayleighScattering">Scattering by the air itself, at the ground: what makes a sky blue.</param>
/// <param name="RayleighScaleHeight">The climb over which that falls to 1/e.</param>
/// <param name="MieScattering">Scattering by haze at the ground, the same for every colour.</param>
/// <param name="MieAbsorption">What haze swallows, likewise.</param>
/// <param name="MieScaleHeight">The climb over which both fall to 1/e.</param>
/// <param name="MieG">How far haze throws light forward, from -1 to 1; the glow around the Sun.</param>
/// <param name="OzoneAbsorption">What ozone swallows where there is most of it.</param>
/// <param name="OzonePeak">The altitude of the most ozone.</param>
/// <param name="OzoneWidth">How thick the layer is, from none through the peak to none.</param>
public sealed record AtmospherePlan(
    double Height,
    Vec3 RayleighScattering, double RayleighScaleHeight,
    double MieScattering, double MieAbsorption, double MieScaleHeight, double MieG,
    Vec3 OzoneAbsorption, double OzonePeak, double OzoneWidth);

/// <summary>How the drawn parts of a model aboard a ship collide.</summary>
public enum ModelCollider
{
    /// <summary>Not at all. The physics shapes in its file still count.</summary>
    None,

    /// <summary>Each part as its own triangles. Doors and other moving parts are left out.</summary>
    Triangles,

    /// <summary>Each part as the convex shape around it: cruder and cheaper.</summary>
    Hulls,
}

/// <summary>A place on a ship that something looks from.</summary>
/// <param name="At">In metres and the ship's frame.</param>
/// <param name="Ahead">The direction it looks in, in the ship's frame. Any length but 0.</param>
/// <param name="Up">The direction of the top of its view. Not the same as <paramref name="Ahead"/>.</param>
public sealed record ViewpointPlan(Vec3 At, Vec3 Ahead, Vec3 Up);

/// <summary>
/// A glTF file a ship is made from, with +Y toward the bow and one unit a metre.
/// Its nodes named <c>VOL_</c> are the space aboard, and its other physics shapes
/// the hull that the world collides with.
/// </summary>
/// <param name="File">Its full path, from <see cref="ModContext.FindFile"/>.</param>
/// <param name="Indoors">Inside the hull, where no light from outside reaches it. Not for what is seen from outside, such as an engine bay.</param>
/// <param name="Collider">How what is aboard collides with it, indoors or not. To what is outside, only the physics shapes in its file are solid.</param>
/// <param name="At">Where its origin goes, in metres and the ship's frame. Unused with <paramref name="On"/>.</param>
/// <param name="On">Attaches it to an earlier model of the ship, by its place in the list; that one must not be attached itself.</param>
/// <param name="Node">With <paramref name="On"/>, the name of the node it goes at.</param>
public sealed record ShipModelPlan(string File, bool Indoors, ModelCollider Collider, Vec3 At = default, int? On = null, string? Node = null);

/// <summary>
/// A lamp fixed to a ship, shining every way alike. Nothing is drawn where it is,
/// and it casts no shadow, so it shines through walls: from deck to deck, but
/// not between what is indoors and what is not.
/// </summary>
/// <param name="At">Where, in metres and the ship's frame.</param>
/// <param name="Colour">The colour of its light, linear red, green and blue. White is 1, 1, 1.</param>
/// <param name="Intensity">How bright, in candela.</param>
/// <param name="Radius">How far it reaches, in metres. It has faded to nothing there.</param>
/// <param name="Indoors">Whether it lights the models that are <see cref="ShipModelPlan.Indoors"/>, or the ones that are not. Never both.</param>
public sealed record ShipLightPlan(Vec3 At, Vec3 Colour, double Intensity, double Radius, bool Indoors);

/// <summary>
/// A display of a ship: a flat screen in one of its models that shows pages
/// (<see cref="IDisplayPage"/>). Two seats made from one model have screens of
/// the same names, so a display goes by the model it is in as well.
/// </summary>
/// <param name="Name">
/// Its own among the ship's, such as <c>pilot_mfd_left</c>: lower case letters,
/// digits and <c>_</c>, starting with a letter.
/// </param>
/// <param name="Model">The model it is in, by its place in <see cref="ShipPlan.Models"/>.</param>
/// <param name="Screen">The name of the screen in that model's file, such as <c>seat_left</c>.</param>
/// <param name="Width">In metres. With <paramref name="Height"/>, it gives pages their proportions.</param>
/// <param name="Height">In metres.</param>
/// <param name="Page">
/// The full name of the page it shows as the game begins, such as
/// <c>base:flight</c>, or null for a blank one. A page that no mod has stops the
/// game as it begins, with a crash report. So does a <paramref name="Screen"/>
/// that the model does not have, once it has loaded, on the player's own ship.
/// </param>
/// <param name="Knobs">
/// Makes it a panel, for these of the ship's knobs, by name. It shows a
/// page registered with <see cref="Displays.RegisterPanel"/> and no other. Null for
/// a display.
/// </param>
/// <param name="Power">The knobs and gauges, by name, that must all be on for it to be lit, or null for one that always is. A gauge is on while it is over 0.</param>
/// <param name="Pages">
/// For a panel, the full names of the pages it has tabs for, in order, the first
/// <paramref name="Page"/> among them. It shows no others. Null for a panel of one
/// page and no tabs. A display has a tab for every page, and none of these.
/// </param>
public sealed record ShipDisplayPlan(
    string Name, int Model, string Screen, double Width, double Height, string? Page = null,
    IReadOnlyList<string>? Knobs = null, IReadOnlyList<string>? Power = null, IReadOnlyList<string>? Pages = null);

/// <summary>A view dome that can be switched off. A dome of a model that no plan names is always on.</summary>
/// <param name="Model">The model it is in, by its place in <see cref="ShipPlan.Models"/>.</param>
/// <param name="Power">The knobs and gauges, by name, that must all be on for it to be lit. A gauge is on while it is over 0.</param>
public sealed record ShipDomePlan(int Model, IReadOnlyList<string> Power);

/// <summary>
/// A material of a ship that glows by how hot it is, such as a radiator's. The model's
/// file gives it an emission map, which is a mask over the glow; without one it stays
/// dark. It lights nothing around it.
/// </summary>
/// <param name="Model">The model it is in, by its place in <see cref="ShipPlan.Models"/>, one that is not attached to another.</param>
/// <param name="Material">
/// The material's name in that model's file. One that nothing drawn there has stops the
/// game once the model has loaded, on the player's own ship.
/// </param>
/// <param name="Gauges">
/// The gauges, by name, that say how hot it is, in kelvin: one for all of it, or four,
/// for the quarters around the model's +Y between its axes, at +X -Z, -X -Z, -X +Z and
/// +X +Z.
/// </param>
/// <param name="Luminance">
/// How bright it is at 1834 K, in candela a square metre: twice that at 2000 K, and a
/// 128th of it at 1000 K. White paint in the Sun has some 30000.
/// </param>
/// <param name="Marker">
/// A node of the model that asks for another model there, by its name, such as one of the
/// places an engine goes. <paramref name="Material"/> is then in that other one's file, and
/// only the copy at this node glows; its quarters are around its own +Y. A node that asks
/// for none stops the game as a missing material does. Null for a material of the model's
/// own.
/// </param>
public sealed record ShipGlowPlan(int Model, string Material, IReadOnlyList<string> Gauges, double Luminance, string? Marker = null);

/// <summary>
/// A part of a ship that moves as a gauge says: a door, a leg, a stick. The model's file
/// gives the part its joint, a <c>joint</c> of <c>hinge</c> or <c>slide</c> and an
/// <c>axis</c> such as <c>-Y</c> in the node's extras.
/// </summary>
/// <remarks>
/// Only the ship that the player at this computer flies moves its parts; any other stands as
/// it was modelled. What collides does not move with what is seen.
/// </remarks>
/// <param name="Model">The model it is in, by its place in <see cref="ShipPlan.Models"/>. That one may be attached to another.</param>
/// <param name="Part">
/// The node's name in that model's file. One that is not there, or has no joint, stops the
/// game once the model has loaded, on the player's own ship.
/// </param>
/// <param name="Gauge">The gauge, by name, that says where it is.</param>
/// <param name="From">What the gauge reads at one end of the movement. Under that, the part stays there.</param>
/// <param name="To">What it reads at the other end, over <paramref name="From"/>. Over that, the part stays there.</param>
/// <param name="Start">Where the part is at <paramref name="From"/>: metres along its axis or degrees about it, by the right hand, from how it was modelled.</param>
/// <param name="End">Where it is at <paramref name="To"/>, likewise.</param>
/// <param name="Carrier">
/// Another part that moves, a child of the same node, that this one goes along with, or null.
/// For a part whose file leaves that to the game, as the foot of a leg that slides out.
/// </param>
public sealed record ShipMovePlan(int Model, string Part, string Gauge, double From, double To, double Start, double End, string? Carrier = null)
{
    /// <summary>Where the part is, in metres or degrees from how it was modelled.</summary>
    /// <param name="gauge">What the gauge reads.</param>
    internal double At(double gauge) => Start + (End - Start) * Math.Clamp((gauge - From) / (To - From), 0, 1);
}

/// <summary>
/// Where an engine of a ship blows out gas that glows. It lights what is around it that is
/// not <see cref="ShipModelPlan.Indoors"/>, through walls, since it casts no shadow. Only the
/// ship that the player at this computer flies has any.
/// </summary>
/// <param name="At">The middle of the nozzle's end, in metres and the ship's frame.</param>
/// <param name="Along">The direction it blows in, in the ship's frame. Any length but 0.</param>
/// <param name="Radius">The nozzle's at its end, in metres.</param>
/// <param name="Length">How long it is at a strength of 1, in metres.</param>
/// <param name="Luminance">How bright it is there, in candela a square metre. White paint in the Sun has some 30000.</param>
/// <param name="Light">The light it gives there, in candela. 0 for none.</param>
/// <param name="Strength">The gauge, by name, that says how strong it is: 0 for none, 1 at full, and over that for an engine pushed past it.</param>
/// <param name="Neon">The gauge that says how much of its colour is the orange of neon, 0 to 1, or null for none: a hot blue-white.</param>
/// <param name="Pulses">The gauge that says how many times a second it pulses, or null for a steady one.</param>
public sealed record ShipPlumePlan(
    Vec3 At, Vec3 Along, double Radius, double Length, double Luminance, double Light, string Strength, string? Neon = null, string? Pulses = null);

/// <summary>A knob of a ship: a switch, a selector.</summary>
/// <param name="Name">Its own among the ship's, such as <c>pilot_mfd_power</c>.</param>
/// <param name="Label">What a panel writes beside it.</param>
/// <param name="Positions">What it can be set to, two at least. The first is off.</param>
/// <param name="Start">The position it is in as the game begins.</param>
public sealed record KnobPlan(string Name, string Label, IReadOnlyList<string> Positions, string Start);

/// <summary>What a ship is, wherever it may be.</summary>
/// <param name="Mass">In kilograms, everything aboard included.</param>
/// <param name="Luminance">How bright its models' glowing parts are at a strength of 1, in candela a square metre.</param>
/// <param name="Models">What it is made from, at least one. The first is not attached to another.</param>
/// <param name="PilotEye">Where the pilot's eyes are, or null for a ship that cannot be flown from a seat.</param>
/// <param name="Sensor">What its view domes show, or null for none.</param>
/// <param name="Lights">Its lamps, or null for none.</param>
/// <param name="Displays">Its displays and panels, or null for none.</param>
/// <param name="Domes">Its view domes that can be switched off, or null for none.</param>
/// <param name="Knobs">Its knobs, or null for none.</param>
/// <param name="PilotModel">The model that is the pilot's seat, by its place in <paramref name="Models"/>: sitting there, a player can touch its displays. Null for none.</param>
/// <param name="Gauges">The names of its gauges, which its systems set and its pages read, or null for none. No knob has the name of one.</param>
/// <param name="Glows">Its materials that glow by how hot they are, or null for none.</param>
/// <param name="Moves">Its parts that move, or null for none. No part is listed twice.</param>
/// <param name="Plumes">What its engines blow out, or null for none.</param>
public sealed record ShipPlan(
    double Mass, double Luminance, IReadOnlyList<ShipModelPlan> Models, ViewpointPlan? PilotEye = null, ViewpointPlan? Sensor = null,
    IReadOnlyList<ShipLightPlan>? Lights = null, IReadOnlyList<ShipDisplayPlan>? Displays = null,
    IReadOnlyList<ShipDomePlan>? Domes = null, IReadOnlyList<KnobPlan>? Knobs = null, int? PilotModel = null,
    IReadOnlyList<string>? Gauges = null, IReadOnlyList<ShipGlowPlan>? Glows = null, IReadOnlyList<ShipMovePlan>? Moves = null,
    IReadOnlyList<ShipPlumePlan>? Plumes = null);

/// <summary>How a ship is at some moment: what differs between two of a kind.</summary>
/// <param name="Owner">Whose it is, or <see cref="PlayerId.None"/>.</param>
/// <param name="Pose">Where it is and which way it points.</param>
/// <param name="Velocity">Of its centre of mass, in metres a second and the world's axes.</param>
/// <param name="Spin">In radians a second about its own axes, by the right hand.</param>
/// <param name="Around">
/// The body that its place and its velocity are about, which is the one that pulls on it.
/// Null for the world's frame: in the field, where there is ground.
/// </param>
public sealed record ShipState(PlayerId Owner, Pose Pose, Vec3 Velocity = default, Vec3 Spin = default, CelestialBody? Around = null);
