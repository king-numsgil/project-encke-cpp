using System.Text;
using Encke.Wire;

namespace Encke;

/// <summary>
/// The world of a game that is beginning. What is in it is up to the mods: it
/// starts empty, but for the ground and the props of a scene that has them.
/// </summary>
/// <remarks>
/// <para>For use during <see cref="ISimMod.OnSimStart"/> only, so far; after that every method throws.</para>
/// <para>
/// The world's frame has no meaning of its own. Positions are in metres and
/// double precision, so nothing needs to be near its middle.
/// </para>
/// </remarks>
public sealed unsafe class SimWorld
{
    private uint _ships;
    private bool _closed;

    internal SimWorld(string scene) => Scene = scene;

    /// <summary>Which scene the game starts in: <c>space</c>, or <c>field</c>, which has terrain, a Sun and a Moon already.</summary>
    public string Scene { get; }

    /// <summary>Adds a star.</summary>
    /// <param name="star">What and where.</param>
    /// <exception cref="ArgumentException">A number makes no sense.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public void AddStar(StarPlan star)
    {
        CheckOpen();
        Check(star.Position.IsFinite && star.Colour.IsFinite && Positive(star.LuminousIntensity), "a star", star);

        var spawn = new StarSpawn
        {
            X = star.Position.X,
            Y = star.Position.Y,
            Z = star.Position.Z,
            LuminousIntensity = star.LuminousIntensity,
            Red = (float)star.Colour.X,
            Green = (float)star.Colour.Y,
            Blue = (float)star.Colour.Z,
        };
        Engine.AddStar(&spawn);
    }

    /// <summary>Adds a planet or a moon.</summary>
    /// <param name="body">What and where.</param>
    /// <exception cref="ArgumentException">A number makes no sense.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public void AddBody(BodyPlan body)
    {
        CheckOpen();
        Check(body.Position.IsFinite && body.Colour.IsFinite && Positive(body.Radius) && double.IsFinite(body.SurfaceGravity)
            && double.IsFinite(body.Roughness) && double.IsFinite(body.SkyFill) && body.Segments is >= 8 and <= 4096, "a body", body);

        AtmosphereSpawn air = default;
        if (body.Atmosphere is { } a)
        {
            Check(Positive(a.Height) && Positive(a.RayleighScaleHeight) && Positive(a.MieScaleHeight) && Positive(a.OzoneWidth)
                && a.RayleighScattering.IsFinite && a.OzoneAbsorption.IsFinite, "an atmosphere", a);
            air = new AtmosphereSpawn
            {
                Height = a.Height,
                RayleighRed = (float)a.RayleighScattering.X,
                RayleighGreen = (float)a.RayleighScattering.Y,
                RayleighBlue = (float)a.RayleighScattering.Z,
                RayleighScaleHeight = (float)a.RayleighScaleHeight,
                MieScattering = (float)a.MieScattering,
                MieAbsorption = (float)a.MieAbsorption,
                MieScaleHeight = (float)a.MieScaleHeight,
                MieG = (float)a.MieG,
                OzoneRed = (float)a.OzoneAbsorption.X,
                OzoneGreen = (float)a.OzoneAbsorption.Y,
                OzoneBlue = (float)a.OzoneAbsorption.Z,
                OzonePeak = (float)a.OzonePeak,
                OzoneWidth = (float)a.OzoneWidth,
            };
        }
        var spawn = new BodySpawn
        {
            X = body.Position.X,
            Y = body.Position.Y,
            Z = body.Position.Z,
            Radius = body.Radius,
            SurfaceGravity = body.SurfaceGravity,
            Red = (float)body.Colour.X,
            Green = (float)body.Colour.Y,
            Blue = (float)body.Colour.Z,
            Roughness = (float)body.Roughness,
            SkyFill = (float)body.SkyFill,
            Segments = body.Segments,
            Atmosphere = body.Atmosphere is null ? null : &air,
        };
        Engine.AddBody(&spawn);
    }

    /// <summary>
    /// Adds a ship. It is there at once, and empty until its models have loaded,
    /// some steps into the game; only then does it move, and appear in
    /// <see cref="SimStep.Ships"/>.
    /// </summary>
    /// <remarks>
    /// The player at this computer is aboard the first ship that is theirs. The
    /// ship's frame has +Y toward the bow, and its models' origins at its own.
    /// </remarks>
    /// <param name="ship">What it is.</param>
    /// <param name="state">How it is as the game begins.</param>
    /// <param name="flown">
    /// Whether it can be flown. One that cannot never appears in
    /// <see cref="SimStep.Ships"/>. It is an object like any other, which can
    /// stand on the ground and come to rest.
    /// </param>
    /// <returns>Its id: 1 for the first ship of a game, 2 for the next.</returns>
    /// <exception cref="ArgumentException">Something in it makes no sense, or a model's file is not there.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public ShipId AddShip(ShipPlan ship, ShipState state, bool flown = true)
    {
        CheckOpen();
        Check(Positive(ship.Mass) && double.IsFinite(ship.Luminance), "a ship", ship);
        Check(state.Pose.Position.IsFinite && state.Pose.Rotation.IsUnit && state.Velocity.IsFinite && state.Spin.IsFinite, "a ship", state);
        CheckModels(ship.Models);

        var lights = new ShipLight[ship.Lights?.Count ?? 0];
        for (int i = 0; i < lights.Length; ++i)
        {
            ShipLightPlan light = ship.Lights![i];
            Check(light.At.IsFinite && light.Colour.IsFinite && Positive(light.Intensity) && Positive(light.Radius), "a ship's light", light);
            lights[i] = new ShipLight
            {
                X = light.At.X,
                Y = light.At.Y,
                Z = light.At.Z,
                Red = (float)light.Colour.X,
                Green = (float)light.Colour.Y,
                Blue = (float)light.Colour.Z,
                Intensity = (float)light.Intensity,
                Radius = (float)light.Radius,
                Indoors = light.Indoors,
            };
        }

        // Every name, one after another.
        var text = new List<byte>();
        var lengths = new (int File, int Node)[ship.Models.Count];
        for (int i = 0; i < lengths.Length; ++i)
        {
            byte[] file = Encoding.UTF8.GetBytes(ship.Models[i].File);
            byte[] node = Encoding.UTF8.GetBytes(ship.Models[i].Node ?? "");
            text.AddRange(file);
            text.AddRange(node);
            lengths[i] = (file.Length, node.Length);
        }

        Viewpoint eye = View(ship.PilotEye);
        Viewpoint sensor = View(ship.Sensor);
        var models = new ShipModel[lengths.Length];
        fixed (byte* names = text.ToArray())
        fixed (ShipModel* first = models)
        fixed (ShipLight* firstLight = lights) // null for an empty array
        {
            byte* at = names;
            for (int i = 0; i < models.Length; ++i)
            {
                ShipModelPlan model = ship.Models[i];
                models[i] = new ShipModel
                {
                    File = at,
                    FileLength = lengths[i].File,
                    On = model.On ?? -1,
                    Node = at + lengths[i].File,
                    NodeLength = lengths[i].Node,
                    Collider = (ColliderKind)model.Collider,
                    Indoors = model.Indoors,
                    X = model.At.X,
                    Y = model.At.Y,
                    Z = model.At.Z,
                };
                at += lengths[i].File + lengths[i].Node;
            }

            var spawn = new ShipSpawn
            {
                Id = _ships + 1,
                Owner = state.Owner.Value,
                Flown = flown,
                Luminance = (float)ship.Luminance,
                X = state.Pose.Position.X,
                Y = state.Pose.Position.Y,
                Z = state.Pose.Position.Z,
                RotationW = state.Pose.Rotation.W,
                RotationX = state.Pose.Rotation.X,
                RotationY = state.Pose.Rotation.Y,
                RotationZ = state.Pose.Rotation.Z,
                VelocityX = state.Velocity.X,
                VelocityY = state.Velocity.Y,
                VelocityZ = state.Velocity.Z,
                SpinX = state.Spin.X,
                SpinY = state.Spin.Y,
                SpinZ = state.Spin.Z,
                Mass = ship.Mass,
                Models = first,
                ModelCount = models.Length,
                PilotEye = ship.PilotEye is null ? null : &eye,
                Sensor = ship.Sensor is null ? null : &sensor,
                Lights = firstLight,
                LightCount = lights.Length,
            };
            Engine.AddShip(&spawn);
        }
        return new ShipId(++_ships);
    }

    /// <summary>
    /// Where a place on a scene's ground is in the world, for something to stand
    /// on it upright.
    /// </summary>
    /// <param name="place">
    /// In metres and the scene's own frame, whose middle is on the ground and
    /// whose +Y is up; Y is the height over the ground at that X and Z.
    /// </param>
    /// <exception cref="InvalidOperationException">The scene has no ground, as space has none, or the game has begun.</exception>
    public Pose OnGround(Vec3 place)
    {
        CheckOpen();
        Check(place.IsFinite, "a place", place);
        var pose = new GroundPose { X = place.X, Y = place.Y, Z = place.Z };
        return Engine.OnGround(&pose)
            ? new Pose(new Vec3(pose.X, pose.Y, pose.Z), new Quat(pose.RotationW, pose.RotationX, pose.RotationY, pose.RotationZ))
            : throw new InvalidOperationException($"the scene \"{Scene}\" has no ground to stand on");
    }

    /// <summary>The game begins: nothing more can be added.</summary>
    internal void Close() => _closed = true;

    private void CheckOpen()
    {
        if (_closed)
        {
            throw new InvalidOperationException("the world can be added to in OnSimStart only");
        }
    }

    private static void CheckModels(IReadOnlyList<ShipModelPlan> models)
    {
        if (models.Count == 0)
        {
            throw new ArgumentException("a ship is made from at least one model");
        }
        for (int i = 0; i < models.Count; ++i)
        {
            ShipModelPlan model = models[i];
            if (!File.Exists(model.File))
            {
                throw new ArgumentException($"there is no model at {model.File}");
            }
            if (!model.At.IsFinite)
            {
                throw new ArgumentException($"{model.File} cannot be at {model.At}");
            }
            if (model.On is { } on)
            {
                if (on < 0 || on >= i || models[on].On is not null)
                {
                    throw new ArgumentException($"{model.File} must be attached to an earlier model that is not attached itself");
                }
                if (string.IsNullOrEmpty(model.Node))
                {
                    throw new ArgumentException($"{model.File} is attached to a model, so it needs the name of a node there");
                }
            }
        }
    }

    private static Viewpoint View(ViewpointPlan? view)
    {
        if (view is null)
        {
            return default;
        }
        Check(view.At.IsFinite && view.Ahead.IsFinite && view.Up.IsFinite && Vec3.Cross(view.Ahead, view.Up).Length > 0, "a viewpoint", view);
        return new Viewpoint
        {
            X = view.At.X,
            Y = view.At.Y,
            Z = view.At.Z,
            AheadX = view.Ahead.X,
            AheadY = view.Ahead.Y,
            AheadZ = view.Ahead.Z,
            UpX = view.Up.X,
            UpY = view.Up.Y,
            UpZ = view.Up.Z,
        };
    }

    private static bool Positive(double value) => value > 0 && double.IsFinite(value);

    private static void Check(bool fine, string what, object value)
    {
        if (!fine)
        {
            throw new ArgumentException($"{what} cannot be made from {value}");
        }
    }
}
