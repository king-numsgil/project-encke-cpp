namespace Encke.Base.Pages;

/// <summary>
/// The sign of a number that always shows one. Written before the number's
/// size, as in <c>$"{Signed.Mark(x)}{Math.Abs(x):F2}"</c>, it keeps a column
/// from jumping as a value crosses zero.
/// </summary>
/// <remarks>
/// The format <c>+0.00;-0.00</c> looks as if it would do, but writes -0.001 as
/// +0.00: it chooses the sign after rounding.
/// </remarks>
internal static class Signed
{
    public static char Mark(double value) => double.IsNegative(value) ? '-' : '+';
}
