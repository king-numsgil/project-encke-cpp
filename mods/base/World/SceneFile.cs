namespace Encke.Base.World;

// How a scene is written in JSON, in scenes/: what is in the world as a game
// begins. scenes/space.json says what each key is for.

/// <summary>A scene. Everything in it has a name of its own, which patches can find it by.</summary>
/// <param name="Ships">The ships.</param>
/// <param name="Bodies">Planets and moons, each after what it goes round.</param>
/// <param name="Stars">Stars, which planets may go round.</param>
public sealed record SceneFile(
    OrderedDictionary<string, SceneShip> Ships,
    OrderedDictionary<string, SceneBody>? Bodies = null,
    OrderedDictionary<string, SceneStar>? Stars = null);

/// <summary>A star. It stands still, and what goes round it does so about there.</summary>
/// <param name="LuminousIntensity">In candela.</param>
/// <param name="Colour">Of its light, linear.</param>
/// <param name="At">In metres and the world's frame.</param>
/// <param name="Radius">In metres.</param>
/// <param name="SurfaceGravity">In metres a second squared.</param>
public sealed record SceneStar(double LuminousIntensity, Vec3 Colour, Vec3 At, double Radius, double SurfaceGravity);

/// <summary>
/// A planet or a moon, placed by one of <paramref name="At"/> and <paramref name="Orbit"/>.
/// The rest is as in <see cref="BodyPlan"/>.
/// </summary>
/// <param name="Radius">In metres.</param>
/// <param name="SurfaceGravity">In metres a second squared.</param>
/// <param name="Colour">sRGB.</param>
/// <param name="Roughness">0 to 1.</param>
/// <param name="SkyFill">Light from above in the shade.</param>
/// <param name="Segments">Of its mesh.</param>
/// <param name="At">In metres and the world's frame, for one that stands still.</param>
/// <param name="Orbit">Or going round a star or another body.</param>
/// <param name="Atmosphere">Its air, if any.</param>
public sealed record SceneBody(
    double Radius, double SurfaceGravity, Vec3 Colour, double Roughness, double SkyFill, int Segments,
    Vec3? At = null, SceneOrbit? Orbit = null, AtmospherePlan? Atmosphere = null);

/// <summary>A ship, placed by one of <paramref name="Over"/> and <paramref name="OnGround"/>.</summary>
/// <param name="Loadout">What it is, such as <c>base:torchship</c>.</param>
/// <param name="Player">Whose it is: 1 for the player at this computer, 0 for nobody.</param>
/// <param name="Flown">Whether it flies. If not, it is an object that can stand on the ground.</param>
/// <param name="Over">Somewhere over a body.</param>
/// <param name="OnGround">Or standing on the scene's ground: metres in the scene's frame, Y over the ground.</param>
/// <param name="Velocity">In metres a second about the body and in the world's axes, besides that of an orbit; none if left out.</param>
public sealed record SceneShip(
    string Loadout, uint Player, bool Flown, OverBody? Over = null, Vec3? OnGround = null, Vec3 Velocity = default);

/// <summary>The ellipse that a body goes round, as in <see cref="OrbitPlan"/>. Angles are in degrees.</summary>
/// <param name="Body">The name in the scene of what it goes round.</param>
/// <param name="HalfAxis">Half the long way across, in metres.</param>
/// <param name="Eccentricity">0 for a circle, to under 1.</param>
/// <param name="Inclination">How far it is tilted from the Earth's equator.</param>
/// <param name="Node">Where it crosses that northward: east of the world's +X, toward its -Z.</param>
/// <param name="Periapsis">Where its lowest point is, from the node on.</param>
/// <param name="Start">Where it is as a new game begins, from the node on.</param>
public sealed record SceneOrbit(
    string Body, double HalfAxis, double Eccentricity, double Inclination, double Node, double Periapsis, double Start);

/// <summary>A place over a body's surface, and a facing there.</summary>
/// <param name="Body">The body's name in the scene.</param>
/// <param name="Latitude">Degrees north of its equator.</param>
/// <param name="Longitude">Degrees east of the world's +X, toward its -Z.</param>
/// <param name="Altitude">In metres, over its radius.</param>
/// <param name="Heading">Where the bow points: degrees from north, by way of east.</param>
/// <param name="Pitch">How far it points above the level, in degrees; below it is negative.</param>
/// <param name="Course">
/// Puts it in a circular orbit, going this way whichever way it points: degrees from north,
/// by way of east. Left out, it is at rest, and falls if the body pulls.
/// </param>
public sealed record OverBody(string Body, double Latitude, double Longitude, double Altitude, double Heading, double Pitch, double? Course = null);
