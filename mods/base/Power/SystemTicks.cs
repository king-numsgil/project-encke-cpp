namespace Encke.Base.Power;

/// <summary>
/// When one of a ship's systems works: ten times a second. A knob that is turned counts
/// at once, and the ticks go on from there, so what follows a press comes out the same
/// whenever it came.
/// </summary>
/// <param name="knobs">Every knob that the system reads.</param>
internal sealed class SystemTicks(Knob[] knobs)
{
    private const int StepsPerTick = 6;

    // How each stood after the last tick, which may have turned some itself.
    private readonly int[] _stood = new int[knobs.Length];
    private bool _begun;
    private int _steps;

    /// <summary>Counts a step.</summary>
    /// <returns>The steps since the last tick if one is due, to be followed by <see cref="Done"/>, or 0.</returns>
    public int Step()
    {
        ++_steps;
        return !_begun || _steps >= StepsPerTick || Turned() ? _steps : 0;
    }

    /// <summary>The tick is over.</summary>
    public void Done()
    {
        _begun = true;
        _steps = 0;
        for (int i = 0; i < knobs.Length; ++i)
        {
            _stood[i] = knobs[i].Index;
        }
    }

    private bool Turned()
    {
        for (int i = 0; i < knobs.Length; ++i)
        {
            if (knobs[i].Index != _stood[i])
            {
                return true;
            }
        }
        return false;
    }
}
