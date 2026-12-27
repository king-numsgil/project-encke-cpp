using Encke;

namespace Brittle;

public sealed class BrittleClientMod : IClientMod
{
    public void OnClientStart(ClientContext context)
    {
        context.Displays.Register("speed", new SpeedPage());
    }
}

/// <summary>Adds a ship to have a display in. Nobody loads its model, so any file will do.</summary>
public sealed class BrittleSimMod : ISimMod
{
    public void OnSimStart(SimContext context) => context.World.AddShip(
        new ShipPlan(1, 1, [new ShipModelPlan(context.Mod.FindFile("mod.json"), false, ModelCollider.None)],
            Displays: [new ShipDisplayPlan("pilot_mfd_centre", 0, "seat_centre", 0.2, 0.2, "brittle:speed")]),
        new ShipState(new PlayerId(1), new Pose(default, new Quat(1, 0, 0, 0))));

    public void OnStep(in SimStep step)
    {
    }
}

/// <summary>Throws over 100 m/s, after drawing its title, with an inner exception and some data.</summary>
internal sealed class SpeedPage : IDisplayPage
{
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Text(10, 20, "SPEED", 40, new Colour(255, 255, 255));
        if (ship.Live.Speed > 100)
        {
            throw new InvalidOperationException("too fast", new ArgumentException("the cause")) { Data = { ["limit"] = 100 } };
        }
    }
}
