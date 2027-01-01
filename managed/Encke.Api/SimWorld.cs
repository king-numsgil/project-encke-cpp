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
/// In space everything is placed from what it goes round: moons from their planet, planets
/// from their star, and ships from whichever pulls on them. Only what goes round nothing is
/// in the world's frame, whose middle has no meaning of its own. Positions are in metres and
/// double precision.
/// </para>
/// </remarks>
public sealed unsafe class SimWorld
{
    private readonly List<PlacedShip> _placed = [];

    // The highest id given out.
    private uint _ships;
    private bool _closed;

    /// <param name="scene">Which scene it is.</param>
    /// <param name="saved">What the game goes on from, or null. Its ships' ids are kept for them.</param>
    internal SimWorld(string scene, SaveDocument? saved = null)
    {
        Scene = scene;
        _ships = saved is null ? 0 : saved.Ships.Select(s => s.Id).Append(saved.LastShip).Max();
        ClockBefore = saved?.Clock ?? 0;
    }

    /// <summary>The highest id a ship has had in this game, before it was saved included.</summary>
    internal uint LastShip => _ships;

    // Stars, planets and moons, in the order they came, which is how the engine numbers them.
    private readonly List<CelestialBody> _bodies = [];

    /// <summary>How long the planets had gone round before this game was loaded, in seconds. The engine counts from there.</summary>
    internal double ClockBefore { get; }

    /// <summary>The body of a number that the engine gave, or null for -1.</summary>
    internal CelestialBody? BodyAt(int index) => index >= 0 && index < _bodies.Count ? _bodies[index] : null;

    // A saved ship, about the body of this game that has the name of hers.
    private ShipState Follow(SavedShip saved)
    {
        CelestialBody? around = _bodies.Find(b => b.FullName == saved.Around);
        if (around is null && saved.Around is not null)
        {
            Engine.Log(LogLevel.Warn, "saves: ", $"{saved.Id} went about {saved.Around}, which is not there now; nothing pulls on her");
        }
        return saved.State with { Around = around };
    }

    private CelestialBody Put(string name, Vec3 position, double radius, double surfaceGravity, double air, OrbitPlan? orbit)
    {
        ArgumentException.ThrowIfNullOrEmpty(name);
        string fullName = $"{Adding}:{name}";
        if (_bodies.Any(b => b.FullName == fullName))
        {
            throw new ArgumentException($"there is a body {fullName} already", nameof(name));
        }
        if (orbit is not null)
        {
            CheckKnown(orbit.Around);
            Check(orbit.Around.Pull > 0 && Positive(surfaceGravity), "an orbit, without a pull at both ends of it,", orbit);
            Check(Positive(orbit.HalfAxis) && orbit.Eccentricity is >= 0 and < 1 && double.IsFinite(orbit.Inclination)
                && double.IsFinite(orbit.Node) && double.IsFinite(orbit.Periapsis) && double.IsFinite(orbit.Start), "an orbit", orbit);
        }
        return new CelestialBody(_bodies.Count, fullName, position, radius, surfaceGravity, air, orbit);
    }

    private void CheckKnown(CelestialBody body)
    {
        if (BodyAt(body.Index) != body)
        {
            throw new ArgumentException($"{body} is a body of another game");
        }
    }

    /// <summary>A ship in the world.</summary>
    /// <param name="Id">Which.</param>
    /// <param name="Mod">The mod that put it there.</param>
    /// <param name="Flown">Whether it can be flown.</param>
    /// <param name="State">How it was as the game began.</param>
    internal sealed record PlacedShip(ShipId Id, string Mod, bool Flown, ShipState State);

    /// <summary>Every ship, in the order they came.</summary>
    internal IReadOnlyList<PlacedShip> Placed => _placed;

    /// <summary>The mod whose turn it is to add things.</summary>
    internal string Adding { get; set; } = "";

    /// <summary>Which scene the game starts in: <c>space</c>, or <c>field</c>, which has terrain, a Sun and a Moon already.</summary>
    public string Scene { get; }

    /// <summary>What the panels, displays and systems of the ships added talk through.</summary>
    internal ShipBus Bus { get; } = new();

    /// <summary>Adds a star.</summary>
    /// <param name="name">What saves call it, as for <see cref="AddBody"/>.</param>
    /// <param name="star">What and where.</param>
    /// <returns>It, for planets to go round.</returns>
    /// <exception cref="ArgumentException">A number makes no sense, or your mod has added one of that name.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public CelestialBody AddStar(string name, StarPlan star)
    {
        CheckOpen();
        Check(star.Position.IsFinite && star.Colour.IsFinite && Positive(star.LuminousIntensity) && star.Radius >= 0
            && double.IsFinite(star.Radius) && star.SurfaceGravity >= 0 && double.IsFinite(star.SurfaceGravity), "a star", star);
        CelestialBody added = Put(name, star.Position, star.Radius, star.SurfaceGravity, 0, null);

        var spawn = new StarSpawn
        {
            X = star.Position.X,
            Y = star.Position.Y,
            Z = star.Position.Z,
            Radius = star.Radius,
            SurfaceGravity = star.SurfaceGravity,
            LuminousIntensity = star.LuminousIntensity,
            Red = (float)star.Colour.X,
            Green = (float)star.Colour.Y,
            Blue = (float)star.Colour.Z,
        };
        Engine.AddStar(&spawn);
        _bodies.Add(added);
        return added;
    }

    /// <summary>Adds a planet or a moon.</summary>
    /// <param name="name">
    /// What saves call it, with your mod's id before it: a ship that was saved about it is put
    /// back about it, wherever it is by then. So keep the name from one version to the next.
    /// The orbit page shows it too.
    /// </param>
    /// <param name="body">What and where. What it goes round has to be added before.</param>
    /// <returns>It, for moons to go round and ships to be placed from.</returns>
    /// <exception cref="ArgumentException">A number makes no sense, or your mod has added one of that name.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public CelestialBody AddBody(string name, BodyPlan body)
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
        CelestialBody added = Put(name, body.Position, body.Radius, body.SurfaceGravity, body.Atmosphere?.Height ?? 0, body.Orbit);
        var orbit = new OrbitSpawn
        {
            Around = added.Around?.Index ?? -1,
            HalfAxis = added.HalfAxis,
            Eccentricity = added.Eccentricity,
            LowestX = added.Lowest.X,
            LowestY = added.Lowest.Y,
            LowestZ = added.Lowest.Z,
            OnwardX = added.Onward.X,
            OnwardY = added.Onward.Y,
            OnwardZ = added.Onward.Z,
            // The engine's clock starts at 0 in every game, one that was loaded too.
            Mean = added.Mean + added.Rate * ClockBefore,
            Rate = added.Rate,
            Reach = added.Reach,
        };
        var spawn = new BodySpawn
        {
            Orbit = added.Around is null ? null : &orbit,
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
        _bodies.Add(added);
        return added;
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
        var id = new ShipId(_ships + 1);
        Add(id, ship, state, flown);
        _ships = id.Value;
        return id;
    }

    /// <summary>
    /// Puts back a ship that was saved, as <see cref="AddShip"/> does a new one: where she
    /// was, moving as she did, with her knobs, gauges and displays as they stood.
    /// </summary>
    /// <remarks>
    /// Add planets and moons before: she is as far from the one that pulled on her as she was,
    /// wherever it is now. The plan may have changed since. A knob, a position, a gauge or a display that it no
    /// longer has is left out, and the log says so. One that is new is as in a new game.
    /// </remarks>
    /// <param name="saved">Which, from <see cref="SavedGame.Ships"/>.</param>
    /// <param name="ship">What she is, built anew.</param>
    /// <returns>Her id, the same as before.</returns>
    /// <exception cref="ArgumentException">She has been put back already, or as for <see cref="AddShip"/>.</exception>
    /// <exception cref="InvalidOperationException">The game has begun.</exception>
    public ShipId RestoreShip(SavedShip saved, ShipPlan ship)
    {
        ArgumentNullException.ThrowIfNull(saved);
        if (_placed.Any(p => p.Id == saved.Id))
        {
            throw new ArgumentException($"{saved.Id} has been put back already", nameof(saved));
        }
        Add(saved.Id, ship, Follow(saved), saved.Flown);

        ShipDocument from = saved.Document;
        var dropped = new List<string>();
        foreach ((string name, string position) in from.Knobs)
        {
            Knob? knob = Bus.Sim.Knobs.Find(saved.Id, name);
            int index = knob?.Find(position) ?? -1;
            if (index < 0)
            {
                dropped.Add(knob is null ? $"the knob {name}" : $"{position} of the knob {name}");
                continue;
            }
            knob!.Set(index);
        }
        foreach ((string name, double value) in from.Gauges)
        {
            if (Bus.Sim.Gauges.Find(saved.Id, name) is { } gauge)
            {
                gauge.Set(value);
            }
            else
            {
                dropped.Add($"the gauge {name}");
            }
        }
        foreach ((string name, string? page) in from.Pages)
        {
            // Whether there is such a page the client halves know. A panel has its own.
            int place = Bus.Sim.Displays.Find(saved.Id, name);
            ShipDisplay? display = place < 0 ? null : Bus.Sim.Displays.Of(saved.Id)[place];
            if (display is null || (display.IsPanel && page != display.Page && !display.Pages.Contains(page)))
            {
                dropped.Add(display is null ? $"the display {name}" : $"{page} on the panel {name}");
                continue;
            }
            display.Show(page);
        }
        foreach ((string name, List<ListScroll> lists) in from.Scrolls)
        {
            // A display that is gone has been told of. A page that is may come back with its mod.
            if (Bus.Sim.Displays.Find(saved.Id, name) is var place and >= 0)
            {
                foreach (ListScroll list in lists)
                {
                    if (list.To is >= 0 and < float.PositiveInfinity)
                    {
                        Bus.Sim.Displays.Of(saved.Id)[place].Scroll(list.Page, list.List, list.To);
                    }
                }
            }
        }
        if (dropped.Count > 0)
        {
            Engine.Log(LogLevel.Warn, "saves: ", $"{saved.Id} no longer has {string.Join(", ", dropped)}");
        }
        return saved.Id;
    }

    private void Add(ShipId id, ShipPlan ship, ShipState state, bool flown)
    {
        CheckOpen();
        Check(Positive(ship.Mass) && double.IsFinite(ship.Luminance), "a ship", ship);
        Check(state.Pose.Position.IsFinite && state.Pose.Rotation.IsUnit && state.Velocity.IsFinite && state.Spin.IsFinite, "a ship", state);
        if (state.Around is { } around)
        {
            CheckKnown(around);
        }
        CheckModels(ship.Models);
        IReadOnlyList<ShipDisplayPlan> screens = ship.Displays ?? [];
        IReadOnlyList<ShipDomePlan> domePlans = ship.Domes ?? [];
        IReadOnlyList<KnobPlan> knobs = ship.Knobs ?? [];
        IReadOnlyList<string> gauges = ship.Gauges ?? [];
        CheckKnobs(knobs);
        CheckGauges(gauges, knobs);
        CheckDisplays(screens, ship.Models.Count, knobs, gauges);
        foreach (ShipDomePlan dome in domePlans)
        {
            if (dome.Model < 0 || dome.Model >= ship.Models.Count)
            {
                throw new ArgumentException("a dome must be in one of the ship's models");
            }
            CheckPower("a dome", dome.Power, knobs, gauges);
        }
        IReadOnlyList<ShipGlowPlan> glowPlans = ship.Glows ?? [];
        CheckGlows(glowPlans, ship.Models, gauges);
        IReadOnlyList<ShipMovePlan> movePlans = ship.Moves ?? [];
        CheckMoves(movePlans, ship.Models.Count, gauges);
        IReadOnlyList<ShipPlumePlan> plumePlans = ship.Plumes ?? [];
        CheckPlumes(plumePlans, gauges);
        if (ship.PilotModel is { } seat && (seat < 0 || seat >= ship.Models.Count))
        {
            throw new ArgumentException("the pilot's seat must be one of the ship's models");
        }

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
        (int At, int Length) Put(string name)
        {
            byte[] bytes = Encoding.UTF8.GetBytes(name);
            text.AddRange(bytes);
            return (text.Count - bytes.Length, bytes.Length);
        }
        var modelNames = ship.Models.Select(m => (File: Put(m.File), Node: Put(m.Node ?? ""))).ToArray();
        var displayNames = screens.Select(d => (Name: Put(d.Name), Screen: Put(d.Screen))).ToArray();
        var glowNames = glowPlans.Select(g => (Material: Put(g.Material), Marker: Put(g.Marker ?? ""))).ToArray();
        var moveNames = movePlans.Select(m => (Part: Put(m.Part), Carrier: Put(m.Carrier ?? ""))).ToArray();

        Viewpoint eye = View(ship.PilotEye);
        Viewpoint sensor = View(ship.Sensor);
        var models = new ShipModel[modelNames.Length];
        var displays = new Wire.ShipDisplay[displayNames.Length];
        ShipDome[] domes = [.. domePlans.Select(d => new ShipDome { Model = d.Model })];
        var glows = new ShipGlow[glowNames.Length];
        var moves = new ShipMove[moveNames.Length];
        ShipPlume[] plumes =
        [
            .. plumePlans.Select(p => new ShipPlume
            {
                X = p.At.X,
                Y = p.At.Y,
                Z = p.At.Z,
                AlongX = p.Along.X,
                AlongY = p.Along.Y,
                AlongZ = p.Along.Z,
                Radius = (float)p.Radius,
                Length = (float)p.Length,
                Luminance = (float)p.Luminance,
                Light = (float)p.Light,
            }),
        ];
        fixed (ShipMove* firstMove = moves)
        fixed (ShipPlume* firstPlume = plumes)
        fixed (ShipDome* firstDome = domes)
        fixed (ShipGlow* firstGlow = glows)
        fixed (byte* names = text.ToArray())
        fixed (ShipModel* first = models)
        fixed (ShipLight* firstLight = lights) // null for an empty array
        fixed (Wire.ShipDisplay* firstDisplay = displays)
        {
            for (int i = 0; i < models.Length; ++i)
            {
                ShipModelPlan model = ship.Models[i];
                models[i] = new ShipModel
                {
                    File = names + modelNames[i].File.At,
                    FileLength = modelNames[i].File.Length,
                    On = model.On ?? -1,
                    Node = names + modelNames[i].Node.At,
                    NodeLength = modelNames[i].Node.Length,
                    Collider = (ColliderKind)model.Collider,
                    Indoors = model.Indoors,
                    X = model.At.X,
                    Y = model.At.Y,
                    Z = model.At.Z,
                };
            }
            for (int i = 0; i < displays.Length; ++i)
            {
                displays[i] = new Wire.ShipDisplay
                {
                    Name = names + displayNames[i].Name.At,
                    NameLength = displayNames[i].Name.Length,
                    Model = screens[i].Model,
                    Screen = names + displayNames[i].Screen.At,
                    ScreenLength = displayNames[i].Screen.Length,
                    Width = (float)screens[i].Width,
                    Height = (float)screens[i].Height,
                };
            }
            for (int i = 0; i < glows.Length; ++i)
            {
                glows[i] = new ShipGlow
                {
                    Material = names + glowNames[i].Material.At,
                    MaterialLength = glowNames[i].Material.Length,
                    Model = glowPlans[i].Model,
                    Marker = names + glowNames[i].Marker.At,
                    MarkerLength = glowNames[i].Marker.Length,
                    Luminance = (float)glowPlans[i].Luminance,
                };
            }
            for (int i = 0; i < moves.Length; ++i)
            {
                moves[i] = new ShipMove
                {
                    Part = names + moveNames[i].Part.At,
                    PartLength = moveNames[i].Part.Length,
                    Model = movePlans[i].Model,
                    Carrier = names + moveNames[i].Carrier.At,
                    CarrierLength = moveNames[i].Carrier.Length,
                };
            }

            var spawn = new ShipSpawn
            {
                Id = id.Value,
                Owner = state.Owner.Value,
                Flown = flown,
                Luminance = (float)ship.Luminance,
                Around = state.Around?.Index ?? -1,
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
                DisplayCount = displays.Length,
                Displays = firstDisplay,
                Domes = firstDome,
                DomeCount = domes.Length,
                PilotModel = ship.PilotModel ?? -1,
                Glows = firstGlow,
                GlowCount = glows.Length,
                MoveCount = moves.Length,
                Moves = firstMove,
                Plumes = firstPlume,
                PlumeCount = plumes.Length,
            };
            Engine.AddShip(&spawn);
        }
        Bus.Add(id, knobs, gauges, screens, domePlans, glowPlans, movePlans, plumePlans);
        _placed.Add(new PlacedShip(id, Adding, flown, state));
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

    private static void CheckKnobs(IReadOnlyList<KnobPlan> knobs)
    {
        var names = new HashSet<string>();
        foreach (KnobPlan knob in knobs)
        {
            if (string.IsNullOrEmpty(knob.Name) || !names.Add(knob.Name))
            {
                throw new ArgumentException($"each of a ship's knobs needs a name of its own, not \"{knob.Name}\"");
            }
            if (knob.Positions.Count < 2 || knob.Positions.Distinct().Count() < knob.Positions.Count)
            {
                throw new ArgumentException($"the knob {knob.Name} needs two positions or more, each with a name of its own");
            }
            if (!knob.Positions.Contains(knob.Start))
            {
                throw new ArgumentException($"the knob {knob.Name} cannot start at \"{knob.Start}\"; it has {string.Join(", ", knob.Positions)}");
            }
        }
    }

    private static void CheckGauges(IReadOnlyList<string> gauges, IReadOnlyList<KnobPlan> knobs)
    {
        // Both, since what needs power names either.
        var names = new HashSet<string>(knobs.Select(k => k.Name));
        foreach (string gauge in gauges)
        {
            if (string.IsNullOrEmpty(gauge) || !names.Add(gauge))
            {
                throw new ArgumentException($"each of a ship's gauges needs a name that no other gauge or knob has, not \"{gauge}\"");
            }
        }
    }

    private static void CheckKnobNames(string what, IReadOnlyList<string>? names, IReadOnlyList<KnobPlan> knobs)
    {
        foreach (string name in names ?? [])
        {
            if (!knobs.Any(k => k.Name == name))
            {
                throw new ArgumentException($"{what} asks for the knob \"{name}\", which the ship does not have; it has {string.Join(", ", knobs.Select(k => k.Name))}");
            }
        }
    }

    private static void CheckPower(string what, IReadOnlyList<string>? names, IReadOnlyList<KnobPlan> knobs, IReadOnlyList<string> gauges)
    {
        foreach (string name in names ?? [])
        {
            if (!knobs.Any(k => k.Name == name) && !gauges.Contains(name))
            {
                throw new ArgumentException($"{what} asks for the knob or gauge \"{name}\", which the ship does not have; it has {string.Join(", ", knobs.Select(k => k.Name).Concat(gauges))}");
            }
        }
    }

    private static void CheckGlows(IReadOnlyList<ShipGlowPlan> glows, IReadOnlyList<ShipModelPlan> models, IReadOnlyList<string> gauges)
    {
        foreach (ShipGlowPlan glow in glows)
        {
            if (glow.Model < 0 || glow.Model >= models.Count || models[glow.Model].On is not null || string.IsNullOrEmpty(glow.Material))
            {
                throw new ArgumentException($"the glow of \"{glow.Material}\" must be a material of one of the ship's models that is not on another");
            }
            if (glow.Marker is "")
            {
                throw new ArgumentException($"the glow of \"{glow.Material}\" needs the name of its marker, or none");
            }
            if (!Positive(glow.Luminance))
            {
                throw new ArgumentException($"the glow of \"{glow.Material}\" needs a luminance over 0, not {glow.Luminance}");
            }
            if (glow.Gauges.Count is not (1 or 4))
            {
                throw new ArgumentException($"the glow of \"{glow.Material}\" goes by one gauge, or by four for its quarters, not {glow.Gauges.Count}");
            }
            foreach (string gauge in glow.Gauges)
            {
                if (!gauges.Contains(gauge))
                {
                    throw new ArgumentException($"the glow of \"{glow.Material}\" asks for the gauge \"{gauge}\", which the ship does not have; it has {string.Join(", ", gauges)}");
                }
            }
        }
    }

    private static void CheckGauge(string what, string gauge, IReadOnlyList<string> gauges)
    {
        if (!gauges.Contains(gauge))
        {
            throw new ArgumentException($"{what} asks for the gauge \"{gauge}\", which the ship does not have; it has {string.Join(", ", gauges)}");
        }
    }

    private static void CheckMoves(IReadOnlyList<ShipMovePlan> moves, int models, IReadOnlyList<string> gauges)
    {
        var parts = new HashSet<(int, string)>();
        foreach (ShipMovePlan move in moves)
        {
            if (move.Model < 0 || move.Model >= models || string.IsNullOrEmpty(move.Part))
            {
                throw new ArgumentException($"the part \"{move.Part}\" that moves must be one of one of the ship's models");
            }
            if (!parts.Add((move.Model, move.Part)))
            {
                throw new ArgumentException($"the part \"{move.Part}\" is to move by two gauges; one can move it");
            }
            if (!double.IsFinite(move.From) || !double.IsFinite(move.To) || !(move.To > move.From) || !double.IsFinite(move.Start) || !double.IsFinite(move.End))
            {
                throw new ArgumentException($"the part \"{move.Part}\" cannot go from {move.Start} to {move.End} while its gauge goes from {move.From} to {move.To}, which must go up");
            }
            CheckGauge($"the part \"{move.Part}\"", move.Gauge, gauges);
        }
        foreach (ShipMovePlan move in moves)
        {
            if (move.Carrier is { } carrier && (carrier == move.Part || !parts.Contains((move.Model, carrier))))
            {
                throw new ArgumentException($"the part \"{move.Part}\" is to go along with \"{carrier}\", which is no other part of its model that moves");
            }
        }
    }

    private static void CheckPlumes(IReadOnlyList<ShipPlumePlan> plumes, IReadOnlyList<string> gauges)
    {
        foreach (ShipPlumePlan plume in plumes)
        {
            Check(plume.At.IsFinite && plume.Along.IsFinite && plume.Along.Length > 0 && Positive(plume.Radius) && Positive(plume.Length)
                && Positive(plume.Luminance) && plume.Light >= 0 && double.IsFinite(plume.Light), "a ship's plume", plume);
            foreach (string gauge in new[] { plume.Strength, plume.Neon, plume.Pulses }.OfType<string>())
            {
                CheckGauge("a plume", gauge, gauges);
            }
        }
    }

    private static void CheckDisplays(IReadOnlyList<ShipDisplayPlan> displays, int models, IReadOnlyList<KnobPlan> knobs, IReadOnlyList<string> gauges)
    {
        var names = new HashSet<string>();
        foreach (ShipDisplayPlan display in displays)
        {
            if (string.IsNullOrEmpty(display.Name) || !names.Add(display.Name))
            {
                throw new ArgumentException($"each of a ship's displays needs a name of its own, not \"{display.Name}\"");
            }
            if (display.Model < 0 || display.Model >= models || string.IsNullOrEmpty(display.Screen))
            {
                throw new ArgumentException($"the display {display.Name} must be a screen of one of the ship's models");
            }
            if (!Positive(display.Width) || !Positive(display.Height))
            {
                throw new ArgumentException($"the display {display.Name} cannot measure {display.Width} by {display.Height} m");
            }
            if (display.Pages is { } pages)
            {
                if (display.Knobs is null)
                {
                    throw new ArgumentException($"the display {display.Name} has a tab for every page; only a panel, with knobs, has pages of its own");
                }
                if (display.Page is null || !pages.Contains(display.Page) || pages.Distinct().Count() < pages.Count)
                {
                    throw new ArgumentException($"the panel {display.Name} must start with one of its pages, each once: {string.Join(", ", pages)}");
                }
            }
            CheckKnobNames($"the display {display.Name}", display.Knobs, knobs);
            CheckPower($"the display {display.Name}", display.Power, knobs, gauges);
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
