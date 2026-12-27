using Encke;

namespace Forgetful;

/// <summary>Adds a ship whose display wants a page that is not there. Nobody loads its model, so any file will do.</summary>
public sealed class ForgetfulSimMod : ISimMod
{
    public void OnSimStart(SimContext context) => context.World.AddShip(
        new ShipPlan(1, 1, [new ShipModelPlan(context.Mod.FindFile("mod.json"), false, ModelCollider.None)],
            Displays: [new ShipDisplayPlan("pilot_mfd_left", 0, "seat_left", 0.2, 0.2, "forgetful:gone")]),
        new ShipState(PlayerId.None, new Pose(default, new Quat(1, 0, 0, 0))));

    public void OnStep(in SimStep step)
    {
    }
}
