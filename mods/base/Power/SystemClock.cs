namespace Encke.Base.Power;

/// <summary>
/// The one clock that every ship's systems go by: ten ticks a second, counted in steps
/// of the simulation. Nothing moves a tick. A knob is turned when its command arrives,
/// and the systems see it at the next tick, a tenth of a second later at most.
/// </summary>
public static class SystemClock
{
    /// <summary>
    /// How many steps make a tick. The engine's <c>kSystemTickSteps</c> in <c>game.hpp</c>
    /// is the same number, by which a scenario's <c>settle</c> ends on a tick.
    /// </summary>
    public const int StepsPerTick = 6;

    /// <summary>Whether the systems work in a step.</summary>
    /// <param name="step">Which, from <see cref="SimStep.Number"/>.</param>
    public static bool Ticks(ulong step) => step % StepsPerTick == 0;
}
