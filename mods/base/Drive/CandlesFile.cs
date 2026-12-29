namespace Encke.Base.Drive;

// How a ship's candles are written in their module's file, under "candles".
// modules/vera_rubin_engines.json says what each key is for. Every figure is for all
// four together, and one candle has a quarter of it. Mass is in kilograms, energy in
// joules, power in watts, temperature in kelvin and time in seconds. A candle's density
// is its plasma's, 0 to 1, and most else follows from it.

/// <summary>Four small fusion engines to land and climb on, that burn neon out of the torch's tank.</summary>
/// <param name="JetPower">What goes into the exhaust at full density. It grows with the density's square.</param>
/// <param name="FullFlow">The neon a second at full density, on <c>AUTO</c>. It grows likewise.</param>
/// <param name="Idle">The density they are lit at, and stay at while the lever is at zero.</param>
/// <param name="ThrottleSeconds">How long from idle to full, and back.</param>
/// <param name="HeaterPower">What the heaters would draw at full density, and at less as much less.</param>
/// <param name="FillEnergy">What filling them with plasma takes on top of that, on the way to idle.</param>
/// <param name="HeatSeconds">How long the heaters take to idle density.</param>
/// <param name="HoldShare">What part of the heaters' power still holds a plasma that is hot and waits, 0 to 1.</param>
/// <param name="SettleSeconds">How long it takes to come down to that.</param>
/// <param name="BankReserve">What heating them leaves in every bank behind bus B, so that the torch can be lit again.</param>
/// <param name="DoorSeconds">How long the tail doors take.</param>
/// <param name="FieldSeconds">How long the check of the magnets takes.</param>
/// <param name="Heat">What heats their structure, and cools it.</param>
public sealed record CandlesFile(
    double JetPower, double FullFlow, double Idle, double ThrottleSeconds, double HeaterPower, double FillEnergy, double HeatSeconds,
    double HoldShare, double SettleSeconds, double BankReserve, double DoorSeconds, double FieldSeconds, CandleHeatFile Heat)
{
    /// <summary>What holding all four at idle draws, in watts, while they are hot and not lit.</summary>
    /// <param name="settled">How far it has come down, 0 to 1.</param>
    public double HoldPower(double settled) => HeaterPower * Idle * (1 - (1 - HoldShare) * settled);

    /// <summary>The thrust of all four, in newtons.</summary>
    /// <param name="density">0 to 1.</param>
    /// <param name="flow">The neon that all four take, in kilograms a second.</param>
    public double Thrust(double density, double flow) => Math.Sqrt(2 * JetPower * density * density * flow);

    /// <summary>The neon that <c>AUTO</c> gives all four, in kilograms a second: for the thrust, and never less than cools them.</summary>
    /// <param name="density">0 to 1.</param>
    public double AutoFlow(double density) => Math.Max(FullFlow * density * density, Heat.At(density) / Heat.NeonTakes);
}

/// <summary>What the plasma leaves in the candles' structure, and the neon takes out of it.</summary>
/// <param name="ByDensity">The heat at full density that goes with the density.</param>
/// <param name="BySquare">The heat at full density that goes with its square, on top.</param>
/// <param name="NeonTakes">What a kilogram of neon carries off, in joules, from a structure at <paramref name="Hold"/>.</param>
/// <param name="Hold">What the neon on <c>AUTO</c> keeps it under.</param>
/// <param name="Trip">Where a candle goes out by itself.</param>
/// <param name="HeatCapacity">In joules a kelvin.</param>
/// <param name="CoolSeconds">How long one that is out takes to lose all but 1/e of its heat.</param>
public sealed record CandleHeatFile(
    double ByDensity, double BySquare, double NeonTakes, double Hold, double Trip, double HeatCapacity, double CoolSeconds)
{
    /// <summary>The heat that goes into the structure of all four, in watts.</summary>
    /// <param name="density">0 to 1.</param>
    public double At(double density) => (ByDensity + BySquare * density) * density;
}
