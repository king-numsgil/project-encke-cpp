using Encke;

namespace Stubborn;

public readonly record struct Poke(int Hard);

/// <summary>Sends a poke whenever "boost" fires.</summary>
public sealed class StubbornClientMod : IClientMod
{
    private InputAction _boost = null!;
    private CommandSender<Poke> _poke = null!;

    public void OnClientStart(ClientContext context)
    {
        _boost = context.Input.Action("boost");
        _poke = context.Commands.Sender<Poke>("poke");
    }

    public void OnInput(in PlayerInput input)
    {
        if (_boost.Fired > 0)
        {
            _poke.Send(new Poke(_boost.Fired));
        }
    }
}

/// <summary>Flies the first ship by its controls. Throws at a poke, at step 3 after flying it, and at the controls of step 5.</summary>
public sealed class StubbornSimMod : ISimMod
{
    public void OnSimStart(SimContext context) =>
        context.Commands.Handle("poke", (PlayerId from, in Poke poke) =>
            throw new InvalidOperationException($"{from} poked it {poke.Hard} times"));

    public void OnControls(in SimStep step)
    {
        if (step.Number == 5)
        {
            throw new InvalidOperationException("hands off");
        }
        SimShip ship = step.Ships[0];
        ship.Controls = ship.Controls with { Thrust = 0.25 };
    }

    public void OnStep(in SimStep step)
    {
        // The bow, so that a test sees the rotation come across.
        SimShip ship = step.Ships[0];
        ship.Fly(ship.Rotation.Rotate(new Vec3(0, ship.Controls.Thrust, 0)), default);
        if (step.Number == 3)
        {
            throw new InvalidOperationException("no further");
        }
    }
}
