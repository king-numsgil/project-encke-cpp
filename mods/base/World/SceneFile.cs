namespace Encke.Base.World;

// How a scene is written in JSON, in scenes/: what is in the world as a game
// begins. scenes/space.json says what each key is for.

/// <summary>A scene. Everything in it has a name of its own, which patches can find it by.</summary>
/// <param name="Ships">The ships.</param>
/// <param name="Bodies">Planets and moons, each after what it is around.</param>
/// <param name="Stars">Stars.</param>
public sealed record SceneFile(
    OrderedDictionary<string, SceneShip> Ships,
    OrderedDictionary<string, SceneBody>? Bodies = null,
    OrderedDictionary<string, SceneStar>? Stars = null);

/// <summary>A star, placed by one of <paramref name="At"/> and <paramref name="Around"/>.</summary>
/// <param name="LuminousIntensity">In candela.</param>
/// <param name="Colour">Of its light, linear.</param>
/// <param name="At">In metres and the world's frame.</param>
/// <param name="Around">Or somewhere from a body.</param>
public sealed record SceneStar(double LuminousIntensity, Vec3 Colour, Vec3? At = null, AroundBody? Around = null);

/// <summary>A planet or a moon, placed as a star is. The rest is as in <see cref="BodyPlan"/>.</summary>
/// <param name="Radius">In metres.</param>
/// <param name="SurfaceGravity">In metres a second squared.</param>
/// <param name="Colour">sRGB.</param>
/// <param name="Roughness">0 to 1.</param>
/// <param name="SkyFill">Light from above in the shade.</param>
/// <param name="Segments">Of its mesh.</param>
/// <param name="At">In metres and the world's frame.</param>
/// <param name="Around">Or somewhere from another body.</param>
/// <param name="Atmosphere">Its air, if any.</param>
public sealed record SceneBody(
    double Radius, double SurfaceGravity, Vec3 Colour, double Roughness, double SkyFill, int Segments,
    Vec3? At = null, AroundBody? Around = null, AtmospherePlan? Atmosphere = null);

/// <summary>A ship, placed by one of <paramref name="Over"/> and <paramref name="OnGround"/>.</summary>
/// <param name="Loadout">What it is, such as <c>base:torchship</c>.</param>
/// <param name="Player">Whose it is: 1 for the player at this computer, 0 for nobody.</param>
/// <param name="Flown">Whether it flies. If not, it is an object that can stand on the ground.</param>
/// <param name="Over">Somewhere over a body.</param>
/// <param name="OnGround">Or standing on the scene's ground: metres in the scene's frame, Y over the ground.</param>
/// <param name="Velocity">In metres a second and the world's frame, besides that of an orbit; none if left out.</param>
public sealed record SceneShip(
    string Loadout, uint Player, bool Flown, OverBody? Over = null, Vec3? OnGround = null, Vec3 Velocity = default);

/// <summary>A place far from a body, by the direction it is in from there.</summary>
/// <param name="Body">The body's name in the scene.</param>
/// <param name="Latitude">Degrees north of its equator.</param>
/// <param name="Longitude">Degrees east of the world's +X, toward its -Z.</param>
/// <param name="Distance">In metres, from its centre.</param>
public sealed record AroundBody(string Body, double Latitude, double Longitude, double Distance);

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
