namespace Encke.Base.Cooling;

// How a ship's cooling is written in its file, under "cooling".
// ships/vera_rubin.json says what each key is for. Heat and energy are in joules,
// power in watts, temperature in kelvin and time in seconds.

/// <summary>What cools a ship's torch: two loops of lithium, two pumps on each, and the hull that they heat.</summary>
/// <param name="Torch">The heat to be rid of.</param>
/// <param name="Lithium">What is in a loop.</param>
/// <param name="Pumps">The four pumps, all alike.</param>
/// <param name="Hull">What radiates it.</param>
public sealed record CoolingFile(TorchHeatFile Torch, LithiumFile Lithium, PumpsFile Pumps, HullFile Hull);

/// <summary>What the torch leaves in the ship while it burns.</summary>
/// <param name="Rate">Its pulses a second with the lever full.</param>
/// <param name="BoostRate">The same while boosted.</param>
/// <param name="PulseHeat">What each pulse leaves behind.</param>
/// <param name="SteadyHeat">What comes on top while it burns at all, in watts.</param>
/// <param name="MostHeld">What it can hold of what the loops do not take away, before it trips.</param>
public sealed record TorchHeatFile(double Rate, double BoostRate, double PulseHeat, double SteadyHeat, double MostHeld);

/// <summary>The lithium of one loop, and the heater that melts it.</summary>
/// <param name="Cold">What it cools down to, and starts at.</param>
/// <param name="Melts">From here it flows.</param>
/// <param name="Hot">What the heater brings it to, and keeps it at.</param>
/// <param name="Heater">The most the heater draws.</param>
/// <param name="HeatCapacity">What a kelvin more takes, in joules.</param>
/// <param name="CoolSeconds">How long it takes to lose all but 1/e of its heat.</param>
public sealed record LithiumFile(double Cold, double Melts, double Hot, double Heater, double HeatCapacity, double CoolSeconds);

/// <summary>What a pump does. It keeps up with the torch by itself.</summary>
/// <param name="One">The most heat a loop carries on one pump, in watts.</param>
/// <param name="Two">The same on both, which is less than twice as much.</param>
/// <param name="LeastPower">What a pump draws with little to carry.</param>
/// <param name="MostPower">What it draws with the most that one can carry.</param>
public sealed record PumpsFile(double One, double Two, double LeastPower, double MostPower);

/// <summary>The hot skin of the hull. Half of it is each loop's.</summary>
/// <param name="HeatCapacity">What a kelvin more takes, in joules, all of it together.</param>
/// <param name="Radiates">What all of it gives off at <paramref name="Limit"/>, in watts.</param>
/// <param name="Limit">The hottest it may be for good.</param>
/// <param name="Danger">Over this it is in danger.</param>
public sealed record HullFile(double HeatCapacity, double Radiates, double Limit, double Danger);
