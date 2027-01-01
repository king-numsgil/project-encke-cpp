using System.Runtime.CompilerServices;
using Encke.Base.Shipbuilding;
using Encke.Base.World;

namespace Encke.Tests;

/// <summary>The game mod's ships and scenes, from its own files and from made-up ones.</summary>
public sealed class ShipbuildingTests : IDisposable
{
    private readonly string _root = Directory.CreateTempSubdirectory("encke-test-").FullName;

    public void Dispose() => Directory.Delete(_root, recursive: true);

    // The game's as they are in the repository.
    private static string BaseFolder([CallerFilePath] string here = "") =>
        Path.GetFullPath(Path.Combine(Path.GetDirectoryName(here)!, "../../mods/base"));

    private ModContext Game(string folder)
    {
        var files = new ContentFiles();
        files.Add("base", folder);
        files.Add("tug", _root);
        return new ModContext("base", "Encke", new Version(0, 1, 0), folder, files);
    }

    private void Put(string file, string text)
    {
        string path = Path.Combine(_root, file);
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, text);
    }

    [Fact]
    public void TheTorchshipIsBuiltFromItsFiles()
    {
        BuiltShip ship = new Shipyard(Game(BaseFolder())).Build("base:torchship");
        Assert.Equal(270000, ship.Plan.Mass);
        Assert.Equal(3 * 9.80665, ship.Limits!.DriveAcceleration);
        Assert.Equal(100000.0 / 270000,ship.Limits.RcsAcceleration);

        Assert.Equal(["torchship.gltf", "torchship_interior.gltf", "control_seat.gltf", "control_seat.gltf"],
            ship.Plan.Models.Select(m => Path.GetFileName(m.File)));
        Assert.All(ship.Plan.Models, m => Assert.True(File.Exists(m.File)));
        Assert.Equal([null, null, 1, 1], ship.Plan.Models.Select(m => m.On));
        Assert.Equal([ModelCollider.None, ModelCollider.Triangles, ModelCollider.Hulls, ModelCollider.Hulls],
            ship.Plan.Models.Select(m => m.Collider));
        Assert.Equal(new Vec3(0, 35.4, 0), ship.Plan.Sensor!.At);
    }

    [Fact]
    public void TheVeraRubinIsBuiltFromHerFiles()
    {
        BuiltShip ship = new Shipyard(Game(BaseFolder())).Build("base:vera_rubin");
        Assert.Equal(700000, ship.Plan.Mass);
        Assert.Equal(0, ship.Limits!.DriveAcceleration);

        // The author's figures: 0.5 g at 595 t with 3.2 of neon to one of pellets, and
        // 3 g with 150.
        Assert.Equal(0.5, ship.Torch!.Thrust(10, 3.2) / 595000 / 9.80665, 0.005);
        Assert.Equal(3, ship.Torch.Thrust(10, 150) / 595000 / 9.80665, 0.01);
        Assert.Equal((1.38e9, 2.76e9), (ship.Torch.LightEnergy, ship.Torch.DriverPower));

        // And 9.27 MN from the candles, whose nozzles each glow at a marker of the hot bay.
        Assert.Equal(9.27e6, ship.Candles!.Thrust(1, ship.Candles.AutoFlow(1)), 5000.0);
        Assert.Equal([null, "Torch", "Candle_A", "Candle_B", "Candle_C", "Candle_D"], ship.Plan.Glows!.Select(g => g.Marker));
        Assert.All(ship.Plan.Models, m => Assert.True(File.Exists(m.File)));

        // Her lamps are in the hot bay, under Engineering's floor.
        Assert.Equal(4, ship.Plan.Lights!.Count);
        Assert.All(ship.Plan.Lights, l => Assert.InRange(l.At.Y, 0, 11.4));

        // The seats are at nodes of the cockpit's file.
        ShipModelPlan[] seats = [.. ship.Plan.Models.Where(m => m.On is not null)];
        Assert.Equal(["Seat_Pilot", "Seat_Copilot", "Seat_Rear_L", "Seat_Rear_R"], seats.Select(m => m.Node));
        Assert.All(seats, m => Assert.Equal("vera_rubin_cockpit.gltf", Path.GetFileName(ship.Plan.Models[m.On!.Value].File)));

        // Three displays to a front seat and one to a rear one, a panel on each
        // of the front seats' armrests, the pilot's two for the ship and her torch, and
        // the commons' wall, which counts as one.
        Assert.Equal(["Seat_Pilot", "Seat_Pilot", "Seat_Pilot", "Seat_Copilot", "Seat_Copilot", "Seat_Copilot", "Seat_Rear_L", "Seat_Rear_R"],
            ship.Plan.Displays!.Where(d => d.Knobs is null).Select(d => ship.Plan.Models[d.Model].Node));
        ShipDisplayPlan centre = ship.Plan.Displays![1];
        Assert.Equal(new ShipDisplayPlan("pilot_mfd_centre", centre.Model, "seat_centre", 0.3, 0.2, "base:flight"), centre with { Power = null });
        Assert.Equal(["avionics_live", "pilot_mfd_power"], centre.Power!);
        Assert.Equal(["pilot_control_left", "pilot_control_right", "pilot_armrest_left", "pilot_armrest_right", "copilot_armrest_left", "copilot_armrest_right", "commons_wall"],
            ship.Plan.Displays!.Where(d => d.Knobs is not null).Select(d => d.Name));

        // She starts cold and dark, but for the armrests, and a selector that asks for
        // no power, and the numbers that go with one.
        Assert.All(ship.Plan.Knobs!.Where(k => !k.Name.StartsWith("doping") && k.Name != "candle_flow"), k => Assert.Equal(k.Positions[0], k.Start));
        Assert.All(ship.Plan.Displays!, d => Assert.Equal(d.Name.Contains("armrest"), d.Power is null));
        Assert.NotNull(ship.Power);
        Assert.Contains("avionics_live", ship.Plan.Gauges!);
        Assert.Equal(["Seat_Pilot", "Seat_Copilot"], ship.Plan.Domes!.Select(d => ship.Plan.Models[d.Model].Node));
        Assert.Equal("Seat_Pilot", ship.Plan.Models[ship.Plan.PilotModel!.Value].Node);
    }

    [Theory]
    [InlineData("m", "[\"heat\"]", null)]
    [InlineData("m", "[\"heat\", \"heat\", \"cold\", \"cold\"]", null)]
    [InlineData("m", "[\"heat\", \"cold\"]", "or by four for its quarters, not 2")]
    [InlineData("m", "[\"haet\"]", "asks for the gauge \"haet\"")]
    [InlineData("seat", "[\"heat\"]", "that is not on another")]
    [InlineData("gone", "[\"heat\"]", "the glow \"skin\" is in \"gone\"")]
    public void AGlowGoesByGauges(string model, string gauges, string? complaint)
    {
        Put("m.gltf", "");
        Put("ships/tug.json", $$"""
            { "name": "Tug", "mass": 100, "luminance": 1, "slots": {}, "gauges": ["heat", "cold"],
              "models": { "m": { "file": "m.gltf", "indoors": false, "collider": "none" },
                          "seat": { "file": "m.gltf", "indoors": true, "collider": "none", "on": "m", "node": "Seat" } },
              "glows": { "skin": { "model": "{{model}}", "material": "Skin", "gauges": {{gauges}}, "luminance": 5 } } }
            """);
        Put("loadouts/tug.json", """{ "ship": "tug:tug", "modules": {} }""");
        var world = new SimWorld("space");
        ShipId Add() => world.AddShip(
            new Shipyard(Game(BaseFolder())).Build("tug:tug").Plan, new ShipState(PlayerId.None, new Pose(default, new Quat(1, 0, 0, 0))));

        if (complaint is null)
        {
            Assert.Equal(1, world.Bus.Client.GlowsOf(Add()).Length);
        }
        else
        {
            Assert.Contains(complaint, Assert.ThrowsAny<Exception>(() => { Add(); }).Message);
        }
    }

    [Theory]
    [InlineData("""{ "model": "m", "parts": ["A", "B"], "gauge": "g", "when": [0, 2], "to": [1, 3] }""", null)]
    [InlineData("""{ "model": "seat", "parts": ["A"], "gauge": "g", "when": [0, 1], "to": [0, 1] }""", null)]
    [InlineData("""{ "model": "gone", "parts": ["A"], "gauge": "g", "when": [0, 1], "to": [0, 1] }""", "the move \"x\" is in \"gone\"")]
    [InlineData("""{ "model": "m", "parts": ["A"], "gauge": "h", "when": [0, 1], "to": [0, 1] }""", "asks for the gauge \"h\"")]
    [InlineData("""{ "model": "m", "parts": ["A"], "gauge": "g", "when": [1, 1], "to": [0, 1] }""", "which must go up")]
    [InlineData("""{ "model": "m", "parts": ["A"], "gauge": "g", "when": [0], "to": [0, 1] }""", "needs two numbers in \"when\"")]
    [InlineData("""{ "model": "m", "parts": ["A", "A"], "gauge": "g", "when": [0, 1], "to": [0, 1] }""", "is to move by two gauges")]
    [InlineData("""{ "model": "m", "parts": ["A", "B"], "with": ["B"], "gauge": "g", "when": [0, 1], "to": [0, 1] }""", "has 2 parts, and 1")]
    [InlineData("""{ "model": "m", "parts": ["A"], "with": ["B"], "gauge": "g", "when": [0, 1], "to": [0, 1] }""", "is to go along with \"B\"")]
    public void APartMovesByAGauge(string move, string? complaint)
    {
        Put("m.gltf", "");
        Put("ships/tug.json", $$"""
            { "name": "Tug", "mass": 100, "luminance": 1, "slots": {}, "gauges": ["g"],
              "models": { "m": { "file": "m.gltf", "indoors": false, "collider": "none" },
                          "seat": { "file": "m.gltf", "indoors": true, "collider": "none", "on": "m", "node": "Seat" } },
              "moves": { "x": {{move}} } }
            """);
        Put("loadouts/tug.json", """{ "ship": "tug:tug", "modules": {} }""");
        var world = new SimWorld("space");
        ShipId Add() => world.AddShip(
            new Shipyard(Game(BaseFolder())).Build("tug:tug").Plan, new ShipState(PlayerId.None, new Pose(default, new Quat(1, 0, 0, 0))));

        if (complaint is null)
        {
            (ShipMovePlan plan, Gauge gauge) = world.Bus.Client.MovesOf(Add())[0];
            Assert.Equal(("A", "g"), (plan.Part, gauge.Name));
            double[] to = [plan.Start, plan.End];
            Assert.Equal([to[0], (to[0] + to[1]) / 2, to[1]], new[] { -5, (plan.From + plan.To) / 2, 9 }.Select(plan.At));
        }
        else
        {
            Assert.Contains(complaint, Assert.ThrowsAny<Exception>(() => { Add(); }).Message);
        }
    }

    [Theory]
    [InlineData("[0, -1, 0]", 1, "burn", null)]
    [InlineData("[0, 0, 0]", 1, "burn", "a ship's plume")]
    [InlineData("[0, -1, 0]", 0, "burn", "a ship's plume")]
    [InlineData("[0, -1, 0]", 1, "brun", "asks for the gauge \"brun\"")]
    public void APlumeGoesByGauges(string along, double radius, string strength, string? complaint)
    {
        Put("m.gltf", "");
        Put("ships/tug.json", """
            { "name": "Tug", "mass": 100, "luminance": 1, "slots": { "engine": { "fits": "engine", "at": [0, 2, 0] } },
              "models": { "m": { "file": "m.gltf", "indoors": false, "collider": "none" } } }
            """);
        Put("modules/engine.json", $$"""
            { "name": "Engine", "fits": "engine", "mass": 0, "gauges": ["burn"],
              "plumes": { "p": { "at": [1, 0, 0], "along": {{along}}, "radius": {{radius}}, "length": 9, "luminance": 1, "light": 0, "strength": "{{strength}}" } } }
            """);
        Put("loadouts/tug.json", """{ "ship": "tug:tug", "modules": { "engine": "tug:engine" } }""");
        ShipPlan plan = new Shipyard(Game(BaseFolder())).Build("tug:tug").Plan;
        Assert.Equal(new Vec3(1, 2, 0), plan.Plumes![0].At);
        var world = new SimWorld("space");
        ShipId Add() => world.AddShip(plan, new ShipState(PlayerId.None, new Pose(default, new Quat(1, 0, 0, 0))));

        if (complaint is null)
        {
            ShipSignals.PlumeGauges gauges = world.Bus.Client.PlumesOf(Add())[0];
            Assert.Equal(("burn", null, null), (gauges.Strength.Name, gauges.Neon, gauges.Pulses));
        }
        else
        {
            Assert.Contains(complaint, Assert.ThrowsAny<Exception>(() => { Add(); }).Message);
        }
    }

    [Theory]
    [InlineData("""{ "k": { "label": "K", "positions": ["OFF", "ON"], "start": "ON" } }""", "k", null)]
    [InlineData("""{ "k": { "label": "K", "positions": ["OFF", "ON"], "start": "HALF" } }""", "k", "the knob k cannot start at \"HALF\"")]
    [InlineData("""{ "k": { "label": "K", "positions": ["ON"], "start": "ON" } }""", "k", "the knob k needs two positions")]
    [InlineData("""{ "k": { "label": "K", "positions": ["ON", "ON"], "start": "ON" } }""", "k", "the knob k needs two positions")]
    [InlineData("""{ "k": { "label": "K", "positions": ["OFF", "ON"], "start": "ON" } }""", "l", "asks for the knob or gauge \"l\"")]
    public void KnobsAreDeclaredBeforeTheyAreUsed(string knobs, string power, string? complaint)
    {
        Put("m.gltf", "");
        Put("ships/tug.json", $$"""
            { "name": "Tug", "mass": 100, "luminance": 1, "slots": {}, "knobs": {{knobs}},
              "models": { "m": { "file": "m.gltf", "indoors": false, "collider": "none" } },
              "domes": { "d": { "model": "m", "power": ["{{power}}"] } } }
            """);
        Put("loadouts/tug.json", """{ "ship": "tug:tug", "modules": {} }""");
        var world = new SimWorld("space");
        ShipId Add() => world.AddShip(
            new Shipyard(Game(BaseFolder())).Build("tug:tug").Plan, new ShipState(PlayerId.None, new Pose(default, new Quat(1, 0, 0, 0))));

        if (complaint is null)
        {
            Assert.True(world.Bus.Sim.Knobs.Find(Add(), "k")!.IsOn);
        }
        else
        {
            Assert.Contains(complaint, Assert.ThrowsAny<Exception>(() => Add()).Message);
        }
    }

    [Theory]
    [InlineData("""{ "d": { "model": "m", "screen": "s", "width": 1, "height": 1 } }""", null)]
    [InlineData("""{ "d": { "model": "seat", "screen": "s", "width": 1, "height": 1 } }""", "the display \"d\" is in \"seat\"")]
    [InlineData("""{ "d": { "model": "m", "screen": "s", "width": 1, "height": 0 } }""", "the display d cannot measure")]
    [InlineData("""{ "d": { "model": "m", "screen": "", "width": 1, "height": 1 } }""", "the display d must be a screen")]
    [InlineData("""{ "d": { "model": "m", "screen": "s", "width": 1, "height": 1, "knobs": [], "page": "a:a", "pages": ["a:b", "a:a"] } }""", null)]
    [InlineData("""{ "d": { "model": "m", "screen": "s", "width": 1, "height": 1, "knobs": [], "page": "a:a", "pages": ["a:b"] } }""", "must start with one of its pages")]
    [InlineData("""{ "d": { "model": "m", "screen": "s", "width": 1, "height": 1, "page": "a:a", "pages": ["a:a"] } }""", "has a tab for every page")]
    public void ADisplayIsAScreenOfOneOfTheModels(string displays, string? complaint)
    {
        Put("m.gltf", "");
        Put("ships/tug.json", $$"""
            { "name": "Tug", "mass": 100, "luminance": 1, "slots": {},
              "models": { "m": { "file": "m.gltf", "indoors": false, "collider": "none" } }, "displays": {{displays}} }
            """);
        Put("loadouts/tug.json", """{ "ship": "tug:tug", "modules": {} }""");
        void Add() => new SimWorld("space").AddShip(
            new Shipyard(Game(BaseFolder())).Build("tug:tug").Plan, new ShipState(PlayerId.None, new Pose(default, new Quat(1, 0, 0, 0))));

        if (complaint is null)
        {
            Add();
        }
        else
        {
            Assert.Contains(complaint, Assert.ThrowsAny<Exception>(Add).Message);
        }
    }

    [Theory]
    [InlineData("""{ "engines": "tug:drive", "mission": "tug:lab" }""", null)]
    [InlineData("""{ "engines": "tug:drive" }""", "nothing is in the slot \"mission\"")]
    [InlineData("""{ "engines": "tug:drive", "mission": "tug:lab", "tail": "tug:lab" }""", "no slot \"tail\"")]
    [InlineData("""{ "engines": "tug:lab", "mission": "tug:lab" }""", "fits \"deck\", and the slot \"engines\" takes \"drive\"")]
    [InlineData("""{ "engines": "tug:drive", "mission": "tug:pusher" }""", "two modules have engines")]
    [InlineData("""{ "engines": "tug:drive", "mission": "tug:nowhere" }""", "nowhere.json")]
    [InlineData("""{ "engines": "tug:drive", "mission": "lab" }""", "not an id")]
    public void ModulesGoInTheSlotsTheyFit(string modules, string? complaint)
    {
        const string Engines = """ "flight": { "drive_g": 2, "boost_g": 3, "rcs_station_newtons": 100, "half_turn_seconds": 10 } """;
        const string Model = """ "models": { "m": { "file": "m.gltf", "indoors": false, "collider": "none" } } """;
        Put("m.gltf", "");
        // A hull with a mission deck, whose modules bring models of their own.
        Put("ships/tug.json", $$"""
            { "name": "Tug", "mass": 100, "luminance": 1, {{Model}},
              "slots": { "engines": { "fits": "drive", "at": [0, 0, 0] }, "mission": { "fits": "deck", "at": [0, 9, 0] } } }
            """);
        Put("modules/drive.json", $$"""{ "name": "Drive", "fits": "drive", "mass": 0, {{Engines}} }""");
        Put("modules/lab.json", $$"""{ "name": "Lab", "fits": "deck", "mass": 900, {{Model}} }""");
        Put("modules/pusher.json", $$"""{ "name": "Pusher", "fits": "deck", "mass": 900, {{Model}}, {{Engines}} }""");
        Put("loadouts/tug.json", $$"""{ "ship": "tug:tug", "modules": {{modules}} }""");

        var shipyard = new Shipyard(Game(BaseFolder()));
        if (complaint is null)
        {
            BuiltShip ship = shipyard.Build("tug:tug");
            Assert.Equal(1000, ship.Plan.Mass);
            Assert.Equal(0.2, ship.Limits!.RcsAcceleration);
            Assert.Equal([new Vec3(0, 0, 0), new Vec3(0, 9, 0)], ship.Plan.Models.Select(m => m.At));
            Assert.Equal(Path.Combine(_root, "m.gltf"), ship.Plan.Models[0].File);
        }
        else
        {
            Assert.Contains(complaint, Assert.Throws<InvalidDataException>(() => shipyard.Build("tug:tug")).Message);
        }
    }

    [Theory]
    [InlineData("\"panel\": \"p\"", "k", "\"m\"", null)]
    [InlineData("\"panel\": \"p\"", "own", "\"m\"", "tug:modules/lamp.json: the ship has a knob \"own\" already")]
    [InlineData("\"panel\": \"p\"", "k", "\"gone\"", "tug:modules/lamp.json: the glow \"g\" is in \"gone\"")]
    [InlineData("\"panel\": \"q\"", "k", "\"m\"", "the panel \"q\", which is not a display with knobs")]
    [InlineData("\"panel\": \"r\"", "k", "\"m\"", "the panel \"r\", which is not a display with knobs")]
    [InlineData(null, "k", "\"m\"", "its slot has no panel for the page \"tug:lamp\"")]
    public void AModuleBringsItsKnobsGaugesGlowsAndPages(string? panel, string knob, string model, string? complaint)
    {
        Put("m.gltf", "");
        // "m" is the ship's, and "bulb" the module's own.
        Put("ships/tug.json", $$"""
            { "name": "Tug", "mass": 100, "luminance": 1, "models": { "m": { "file": "m.gltf", "indoors": false, "collider": "none" } },
              "slots": { "lamp": { "fits": "lamp", "at": [0, 0, 0]{{(panel is null ? "" : ", " + panel)}} } },
              "knobs": { "own": { "label": "OWN", "positions": ["OFF", "ON"], "start": "OFF" } },
              "displays": { "p": { "model": "m", "screen": "s", "width": 1, "height": 1, "knobs": ["own"], "pages": ["tug:other"] },
                            "r": { "model": "m", "screen": "s", "width": 1, "height": 1 } } }
            """);
        Put("modules/lamp.json", $$"""
            { "name": "Lamp", "fits": "lamp", "mass": 1, "models": { "bulb": { "file": "m.gltf", "indoors": false, "collider": "none" } },
              "knobs": { "{{knob}}": { "label": "K", "positions": ["OFF", "ON"], "start": "ON" } }, "gauges": ["heat"], "pages": ["tug:lamp"],
              "glows": { "g": { "model": {{model}}, "material": "M", "gauges": ["heat"], "luminance": 5 },
                         "h": { "model": "bulb", "material": "M", "gauges": ["heat"], "luminance": 5 } } }
            """);
        Put("loadouts/tug.json", """{ "ship": "tug:tug", "modules": { "lamp": "tug:lamp" } }""");
        ShipPlan Build() => new Shipyard(Game(BaseFolder())).Build("tug:tug").Plan;

        if (complaint is null)
        {
            ShipPlan plan = Build();
            new SimWorld("space").AddShip(plan, new ShipState(PlayerId.None, new Pose(default, new Quat(1, 0, 0, 0))));
            Assert.Equal(["own", "k"], plan.Knobs!.Select(k => k.Name));
            Assert.Equal(["own", "k"], plan.Displays![0].Knobs!);

            // Its page is the first tab, and what the panel starts with.
            Assert.Equal(["tug:lamp", "tug:other"], plan.Displays[0].Pages!);
            Assert.Equal("tug:lamp", plan.Displays[0].Page);
            Assert.Equal([0, 1], plan.Glows!.Select(g => g.Model));
        }
        else
        {
            Assert.Contains(complaint, Assert.Throws<InvalidDataException>(Build).Message);
        }
    }

    [Theory]
    [InlineData("""{ "rcs_station_newtons": 100, "half_turn_seconds": 10 }""", "it needs a port \"torch\" for power, and one for heat")]
    [InlineData("""{ "rcs_station_newtons": 100, "half_turn_seconds": 10, "drive_g": 3, "boost_g": 6 }""", "without drive_g and boost_g")]
    public void ATorchNeedsWhatItBurnsAndSaysItselfWhatItGives(string flight, string complaint)
    {
        Put("m.gltf", "");
        Put("ships/tug.json", """
            { "name": "Tug", "mass": 100, "luminance": 1, "slots": { "engines": { "fits": "drive", "at": [0, 0, 0] } },
              "models": { "m": { "file": "m.gltf", "indoors": false, "collider": "none" } } }
            """);
        Put("modules/drive.json", $$"""
            { "name": "Drive", "fits": "drive", "mass": 0, "flight": {{flight}},
              "torch": { "pellet": 1, "exhaust": 1, "rate": 1, "boost_rate": 1, "pulse_energy": 1, "light_pulses": 1, "tap_spare": 1, "auto_g": 1,
                         "field": { "seconds": 1, "cool_seconds": 1, "power": 1 }, "drivers": { "seconds": 1, "cool_seconds": 1, "power": 1 },
                         "heat": { "pulse_heat": 1, "steady_heat": 0 } } }
            """);
        Put("loadouts/tug.json", """{ "ship": "tug:tug", "modules": { "engines": "tug:drive" } }""");
        string message = Assert.Throws<InvalidDataException>(() => new Shipyard(Game(BaseFolder())).Build("tug:tug")).Message;
        Assert.Contains("tug:modules/drive.json", message);
        Assert.Contains(complaint, message);
    }

    [Fact]
    public void TheSpaceSceneIsBuiltAndTheFieldNeedsGround()
    {
        ModContext game = Game(BaseFolder());
        var space = new SimWorld("space") { Adding = "base" };
        ShipId ship = Assert.Single(SceneBuilder.Build(game, space).Ships).Id;
        Assert.Equal(new ShipId(1), ship);

        // In low orbit, and level: going neither up nor down.
        ShipState start = space.Placed[0].State;
        Vec3 up = start.Pose.Position;
        Assert.Equal("base:earth", start.Around!.FullName);
        Assert.Equal(6771000, up.Length, 1e-6);
        Assert.InRange(start.Velocity.Length, 7672, 7673);
        Assert.InRange((start.Velocity.X * up.X + start.Velocity.Y * up.Y + start.Velocity.Z * up.Z) / up.Length, -1e-6, 1e-6);

        // The Sun is 12 degrees north there, a year and a month are as long as they are, and the
        // Moon's sphere of influence is as far as it is always said to be.
        CelestialBody earth = start.Around;
        CelestialBody moon = Assert.Single(earth.Moons);
        Vec3 sun = earth.At(0).Place * -1;
        Assert.InRange(Math.Asin(sun.Y / sun.Length) * 180 / Math.PI, 12.03, 12.04);
        Assert.InRange(2 * Math.PI / earth.Rate / 86400, 365, 366);
        Assert.InRange(2 * Math.PI / moon.Rate / 86400, 27, 28);
        Assert.InRange(moon.Reach, 6.60e7, 6.64e7);
        Assert.InRange(earth.Reach, 9.2e8, 9.3e8);

        // There is no engine here, and so no ground.
        string message = Assert.Throws<InvalidDataException>(() => SceneBuilder.Build(game, new SimWorld("field"))).Message;
        Assert.Contains("scenes/field.json: ships, \"torchship\"", message);
        Assert.Contains("no ground", message);

        // A lamp must reach somewhere.
        ShipPlan dark = new Shipyard(game).Build("base:vera_rubin").Plan with { Lights = [new ShipLightPlan(default, new Vec3(1, 1, 1), 100, 0, false)] };
        Assert.Contains("a ship's light", Assert.Throws<ArgumentException>(
            () => space.AddShip(dark, new ShipState(PlayerId.None, new Pose(default, new Quat(1, 0, 0, 0))))).Message);

        space.Close();
        Assert.Throws<InvalidOperationException>(() => space.OnGround(default));
    }

    [Fact]
    public void AUniverseGetsWhatIsNewInTheSceneAndNotWhatItLost()
    {
        ModContext game = Game(BaseFolder());
        int Loaded(string[]? had)
        {
            var save = new SaveDocument(SaveJson.Format, "test", DateTime.UtcNow, "space", 9, 0, [], 4, [], []);
            if (had is not null)
            {
                new SaveWriter("base", save).Write("scene_ships", had);
            }
            BuiltScene scene = SceneBuilder.Build(game, new SimWorld("space", save), new SavedGame("base", new ModLog("base"), save));
            Assert.Contains("player", scene.Entries);
            Assert.All(scene.Ships, s => Assert.Equal(new ShipId(5), s.Id));
            Assert.All(had ?? [], h => Assert.Contains(h, scene.Entries));
            return scene.Ships.Count;
        }
        Assert.Equal(1, Loaded(["an_old_tug"]));
        Assert.Equal(0, Loaded(["player"]));

        // A save that does not say is taken to have had them all.
        Assert.Equal(0, Loaded(null));
    }

    [Fact]
    public void AShipThatWasSavedStaysWithItsPlanet()
    {
        ShipPlan plan = new Shipyard(Game(BaseFolder())).Build("base:vera_rubin").Plan;
        static BodyPlan Ball(double radius, double gravity, OrbitPlan? orbit = null) =>
            new(default, radius, gravity, new Vec3(1, 1, 1), 1, 0, 64, null, orbit);
        var place = new Vec3(1.0 / 3, 7e6, 0.1);

        var ship = new ShipDocument(2, "base", 1, true, "base:earth", place, Quat.Identity, default, default, [], [], [], [], []);
        var save = new SaveDocument(SaveJson.Format, "test", DateTime.UtcNow, "space", 9, 1e6, [], 6, [ship], []);
        ShipState Loaded(string body)
        {
            var world = new SimWorld("space", save) { Adding = "base" };
            Assert.Equal(1e6, world.ClockBefore);
            world.AddBody("other", Ball(6e6, 1));
            world.AddBody(body, Ball(6e6, 1));
            world.RestoreShip(new SavedGame("base", new ModLog("base"), save).Ships[0], plan);

            // Those that were lost had numbers up to 6.
            Assert.Equal(new ShipId(7), world.AddShip(plan, new ShipState(PlayerId.None, new Pose(default, Quat.Identity))));
            return world.Placed[0].State;
        }
        Assert.Equal(("base:earth", place), (Loaded("earth").Around?.FullName, Loaded("earth").Pose.Position));
        Assert.Equal((null, place), (Loaded("mars").Around, Loaded("mars").Pose.Position));

        // What makes no sense to go round is said as it is added.
        var space = new SimWorld("space") { Adding = "base" };
        CelestialBody earth = space.AddBody("earth", Ball(6e6, 10));
        var orbit = new OrbitPlan(earth, 4e8, 0.05, 20, 0, 0, 0);
        void Wrong(string complaint, string name, BodyPlan body) =>
            Assert.Contains(complaint, Assert.Throws<ArgumentException>(() => space.AddBody(name, body)).Message);
        Wrong("base:earth", "earth", Ball(1, 1));
        Wrong("a pull at both ends", "moon", Ball(1e6, 0, orbit));
        Wrong("an orbit", "moon", Ball(1e6, 1, orbit with { Eccentricity = 1 }));
        Wrong("another game", "moon", Ball(1e6, 1, orbit with { Around = Loaded("earth").Around! }));
        Assert.Empty(earth.Moons);
        Assert.Same(space.AddBody("moon", Ball(1e6, 1, orbit)), Assert.Single(earth.Moons));
    }

    [Fact]
    public void ACompassPointsTheShip()
    {
        static void Near(Vec3 expected, Vec3 actual) => Assert.True((expected - actual).Length < 1e-12, $"{expected}, not {actual}");

        // On the equator at +X, which turns toward -Z.
        var compass = new Compass(0, 0);
        Near(new Vec3(1, 0, 0), compass.Up);
        Near(new Vec3(0, 1, 0), compass.North);
        Near(new Vec3(0, 0, -1), compass.East);

        var elsewhere = new Compass(62, -34);
        Near(elsewhere.Up, Vec3.Cross(elsewhere.East, elsewhere.North));

        // The bow is the ship's +Y, the pilot's head its -Z.
        foreach ((double heading, Vec3 ahead) in new[] { (0.0, elsewhere.North), (90.0, elsewhere.East), (180.0, elsewhere.North * -1) })
        {
            Quat level = elsewhere.Facing(heading, 0);
            Near(ahead, level.Rotate(new Vec3(0, 1, 0)));
            Near(elsewhere.Up, level.Rotate(new Vec3(0, 0, -1)));
            Near(new Vec3(0, 1, 0), level.Inverse.Rotate(ahead));
        }
        Vec3 climbing = elsewhere.Facing(90, 30).Rotate(new Vec3(0, 1, 0));
        Near(elsewhere.East * Math.Sqrt(0.75) + elsewhere.Up * 0.5, climbing);
        Assert.Throws<ArgumentException>(() => Quat.FromAxes(new Vec3(1, 0, 0), new Vec3(0, 1, 0), new Vec3(0, 0, -1)));
    }
}
