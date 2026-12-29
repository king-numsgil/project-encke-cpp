using Encke.Wire;

namespace Encke.Tests;

public unsafe class SimTests
{
    private readonly record struct Say(int Word);
    private readonly record struct Shout(double Word);

    [Fact]
    public void CommandsArriveInTheOrderSentAcrossKindsFromWhoeverSentThem()
    {
        var queue = new CommandQueue();
        var heard = new List<string>();
        var sim = new SimCommands("mine", queue);
        sim.Handle("say", (PlayerId from, in Say c) => heard.Add($"{from} says {c.Word}"));
        sim.Handle("shout", (PlayerId from, in Shout c) => heard.Add($"{from} shouts {c.Word}"));
        queue.Seal();

        var client = new ClientCommands("mine", queue);
        CommandSender<Say> say = client.Sender<Say>("say");
        CommandSender<Shout> shout = client.Sender<Shout>("shout");
        queue.LocalPlayer = new PlayerId(1);
        say.Send(new Say(1));
        shout.Send(new Shout(2));
        queue.LocalPlayer = new PlayerId(2);
        say.Send(new Say(3));
        Assert.Empty(heard);

        queue.Deliver();
        Assert.Equal(["player 1 says 1", "player 1 shouts 2", "player 2 says 3"], heard);
        queue.Deliver();
        Assert.Equal(3, heard.Count);
    }

    [Fact]
    public void CommandMistakesAreNamed()
    {
        var queue = new CommandQueue();
        var sim = new SimCommands("mine", queue);
        sim.Handle("say", (PlayerId _, in Say _) => { });
        Assert.Contains("mine:say", Assert.Throws<ArgumentException>(() => sim.Handle("say", (PlayerId _, in Say _) => { })).Message);
        // Another mod's may have the same name.
        new SimCommands("other", queue).Handle("say", (PlayerId _, in Shout _) => { });
        queue.Seal();
        Assert.Throws<InvalidOperationException>(() => sim.Handle("late", (PlayerId _, in Say _) => { }));

        var client = new ClientCommands("mine", queue);
        Assert.Contains("\"whisper\"", Assert.Throws<ArgumentException>(() => client.Sender<Say>("whisper")).Message);
        Assert.Contains("Shout", Assert.Throws<ArgumentException>(() => client.Sender<Shout>("say")).Message);
    }

    [Fact]
    public void SendingAndDeliveringMakesNoGarbage()
    {
        var queue = new CommandQueue();
        int sum = 0;
        new SimCommands("mine", queue).Handle("say", (PlayerId _, in Say c) => sum += c.Word);
        queue.Seal();
        CommandSender<Say> say = new ClientCommands("mine", queue).Sender<Say>("say");
        void Round()
        {
            say.Send(new Say(1));
            say.Send(new Say(2));
            queue.Deliver();
        }
        for (int i = 0; i < 100; ++i)
        {
            Round();
        }
        long before = GC.GetAllocatedBytesForCurrentThread();
        for (int i = 0; i < 100; ++i)
        {
            Round();
        }
        Assert.Equal(0, GC.GetAllocatedBytesForCurrentThread() - before);
        Assert.Equal(600, sum);
    }

    [Fact]
    public void AShipNobodyFliesCoastsAndOneIsFlownOnceAStep()
    {
        var wire = new ShipStep { Ship = 4, SpinX = 1, SpinY = 2, SpinZ = 3, Throttle = 0.5, Assist = true };
        var ship = new SimShip();
        ship.Begin(in wire);
        ship.End(ref wire);
        Assert.Equal((1, 2, 3), (wire.SpinX, wire.SpinY, wire.SpinZ));
        Assert.Equal((0, 0, 0), (wire.AccelerationX, wire.AccelerationY, wire.AccelerationZ));
        Assert.Equal((0.5, true), (wire.Throttle, wire.Assist));

        Assert.Throws<ArgumentException>(() => ship.Fly(new Vec3(double.NaN, 0, 0), default));
        ship.Fly(new Vec3(7, 8, 9), new Vec3(4, 5, 6));
        Assert.Contains("ship 4", Assert.Throws<InvalidOperationException>(() => ship.Fly(default, default)).Message);
        ship.End(ref wire);
        Assert.Equal((7, 8, 9), (wire.AccelerationX, wire.AccelerationY, wire.AccelerationZ));
        Assert.Equal((4, 5, 6), (wire.SpinX, wire.SpinY, wire.SpinZ));

        ship.Begin(in wire);
        ship.Fly(default, default);
    }

    [Fact]
    public void ControlsAreHandsOffEachStepAndSetInTheirPartOfItOnly()
    {
        var wire = new ShipStep { Ship = 4, Assist = true, RotationW = 1 };
        var ship = new SimShip();
        ship.Begin(in wire);
        Assert.Equal((FlightControls.Centred(assist: true), Quat.Identity), (ship.Controls, ship.Rotation));
        FlightControls burn = ship.Controls with { Thrust = 1 };
        Assert.Contains("ship 4 can be set in OnControls only", Assert.Throws<InvalidOperationException>(() => ship.Controls = burn).Message);

        ship.ControlsOpen = true;
        ship.Controls = burn;
        Assert.Throws<ArgumentException>(() => ship.Controls = burn with { Turn = new Vec3(0, double.NaN, 0) });
        Assert.Equal(burn, ship.Controls);

        ship.Begin(new ShipStep { Ship = 4 });
        Assert.Equal((FlightControls.Centred(assist: false), false), (ship.Controls, ship.ControlsOpen));
    }

    [Fact]
    public void ActionsKeepTheirMeaningWhenTheBindingsChange()
    {
        var actions = new InputActions();
        actions.SetNames(["boost", "thrust"]);
        InputAction thrust = actions.Find("thrust");
        Assert.Same(thrust, actions.Find("thrust"));
        Assert.Contains("boost, thrust", Assert.Throws<ArgumentException>(() => actions.Find("warp")).Message);

        ActionValue* values = stackalloc ActionValue[3];
        values[1] = new ActionValue { X = 0.5f, Active = true, Fired = 2 };
        actions.Take(values, 2);
        Assert.Equal((0.5f, true, 2), (thrust.X, thrust.Active, thrust.Fired));

        // One added before it moves it along; one gone reads as idle.
        actions.SetNames(["boost", "honk", "thrust"]);
        values[2] = new ActionValue { X = -1 };
        actions.Take(values, 3);
        Assert.Equal((-1f, false, 0), (thrust.X, thrust.Active, thrust.Fired));
        actions.SetNames(["boost"]);
        actions.Take(values, 1);
        Assert.Equal(0f, thrust.X);
    }

    private sealed record Tuning(double DriveG, string Name);

    [Theory]
    [InlineData("""{ "drive_g": 3.0, "name": "x" } // fine""", null)]
    [InlineData("""{ "drive_g": 3.0 }""", "name")]
    [InlineData("""{ "drive_g": 3.0, "name": "x", "warp": 1 }""", "warp")]
    [InlineData("""{ "drive_g": "fast", "name": "x" }""", "drive_g")]
    public void AModsOwnJsonIsReadStrictly(string json, string? complaint)
    {
        string directory = Directory.CreateTempSubdirectory("encke-test-").FullName;
        try
        {
            File.WriteAllText(Path.Combine(directory, "tuning.json"), json);
            var files = new ContentFiles();
            files.Add("mine", directory);
            var mod = new ModContext("mine", "Mine", new Version(1, 0, 0), directory, files);
            if (complaint is null)
            {
                Assert.Equal(new Tuning(3, "x"), mod.ReadJson<Tuning>("tuning.json"));
                Assert.Contains("nowhere.json", Assert.Throws<InvalidDataException>(() => mod.ReadJson<Tuning>("nowhere.json")).Message);
            }
            else
            {
                string message = Assert.Throws<InvalidDataException>(() => mod.ReadJson<Tuning>("tuning.json")).Message;
                Assert.StartsWith("mine: tuning.json: ", message);
                Assert.Contains(complaint, message);
            }
        }
        finally
        {
            Directory.Delete(directory, recursive: true);
        }
    }
}
