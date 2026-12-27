using Encke.Wire;

namespace Encke.Tests;

/// <summary>What a ship's panels and systems talk through.</summary>
public class ShipBusTests
{
    private static readonly ShipId s_ship = new(1);

    private static (ShipBus Bus, CommandQueue Commands, SimShip Ship) Bus()
    {
        var bus = new ShipBus();
        bus.Add(s_ship, [new KnobPlan("pump", "PUMP", ["OFF", "ON"], "OFF")], ["flow", "heat"],
            [new ShipDisplayPlan("screen", 0, "s", 1, 1, "base:a", null, ["pump", "flow"])], [new ShipDomePlan(0, ["heat"])]);
        var commands = new CommandQueue();
        bus.Listen(commands);
        commands.Seal();
        var ship = new SimShip { Knobs = bus.Sim.Knobs, Gauges = bus.Sim.Gauges };
        ship.Begin(new ShipStep { Ship = s_ship.Value });
        return (bus, commands, ship);
    }

    [Fact]
    public void APanelsChangeComesBackAsAnUpdate()
    {
        (ShipBus bus, CommandQueue commands, _) = Bus();
        Knob panel = bus.Client.Knobs.Find(s_ship, "pump")!;
        Assert.NotSame(panel, bus.Sim.Knobs.Find(s_ship, "pump"));

        ShipKnobs.Sender(commands).Send(new TurnKnob(s_ship, panel.Place, 1));
        ShipDisplays.Sender(commands).Send(ShipDisplays.Ask(s_ship, 0, "base:b"));
        commands.Deliver();
        Assert.False(panel.IsOn);
        Assert.Equal("base:a", bus.Client.Displays.Of(s_ship)[0].Page);
        bus.Publish();
        Assert.True(panel.IsOn);
        Assert.Equal("base:b", bus.Client.Displays.Of(s_ship)[0].Page);
    }

    [Fact]
    public void ASystemTellsPanelsAndOtherSystems()
    {
        (ShipBus bus, _, SimShip ship) = Bus();
        ShipDisplay screen = bus.Client.Displays.Of(s_ship)[0];
        ship.Turn(ship.Knob("pump")!, "ON");
        ship.SetGauge("flow", 2.5);

        // Another system in the same step, but no page before the step is over.
        Assert.Equal(2.5, ship.Gauge("flow")!.Value);
        Assert.Equal(0, bus.Client.Gauges.Find(s_ship, "flow")!.Value);
        Assert.False(screen.Lit);
        bus.Publish();
        Assert.Equal(2.5, bus.Client.Gauges.Find(s_ship, "flow")!.Value);
        Assert.True(screen.Lit);
        Assert.False(bus.Client.Displays.DomesOf(s_ship)[0].Lit);
    }

    [Fact]
    public void MistakesAreNamed()
    {
        (ShipBus bus, _, SimShip ship) = Bus();
        Assert.Contains("no gauge \"flwo\"", Assert.Throws<ArgumentException>(() => ship.SetGauge("flwo", 1)).Message);
        Assert.Contains("cannot read", Assert.Throws<ArgumentException>(() => ship.SetGauge("flow", double.NaN)).Message);
        Assert.Contains("no position \"HALF\"", Assert.Throws<ArgumentException>(() => ship.Turn(ship.Knob("pump")!, "HALF")).Message);
        Assert.Contains("not one of ship 1's", Assert.Throws<ArgumentException>(() => ship.Turn(bus.Client.Knobs.Find(s_ship, "pump")!, "ON")).Message);
        Assert.Null(ship.Gauge("pump"));
    }
}
