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

/// <summary>Throws at a poke, and at step 3 after flying the first ship.</summary>
public sealed class StubbornSimMod : ISimMod
{
    public void OnSimStart(SimContext context) =>
        context.Commands.Handle("poke", (PlayerId from, in Poke poke) =>
            throw new InvalidOperationException($"{from} poked it {poke.Hard} times"));

    public void OnStep(in SimStep step)
    {
        step.Ships[0].Fly(new Vec3(0, 1, 0), default);
        if (step.Number == 3)
        {
            throw new InvalidOperationException("no further");
        }
    }
}
