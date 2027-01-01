namespace Encke.Base.Drive;

// How a torch is written in its module's file, under "torch", and the tanks it burns
// from in the ship's, under "tanks". modules/vera_rubin_torch.json and
// ships/vera_rubin.json say what each key is for. Mass is in kilograms, energy in
// joules, power in watts and time in seconds.

/// <summary>A main drive that bursts pellets of fuel, some every second, and can thicken its exhaust with neon.</summary>
/// <param name="Pellet">What one pellet weighs.</param>
/// <param name="Exhaust">How fast the exhaust is without neon, in metres a second.</param>
/// <param name="Rate">Its pulses a second with the lever full.</param>
/// <param name="BoostRate">The same while boosted.</param>
/// <param name="PulseEnergy">What its drivers take for a pulse.</param>
/// <param name="LightPulses">How many pulses the banks pay for to light it.</param>
/// <param name="TapSpare">What the tap gives the ship for every pulse, over what the drivers take.</param>
/// <param name="AutoG">What doping on <c>AUTO</c> holds the full lever at, in g, whatever the ship weighs.</param>
/// <param name="Field">The nozzle's magnetic field.</param>
/// <param name="Drivers">The lasers that burst the pellets.</param>
/// <param name="Heat">What it leaves in the ship while it burns.</param>
/// <param name="Bell">How hot its bell gets, or none for one that stays cold to look at.</param>
public sealed record TorchFile(
    double Pellet, double Exhaust, double Rate, double BoostRate, double PulseEnergy, int LightPulses, double TapSpare,
    double AutoG, WarmUpFile Field, WarmUpFile Drivers, TorchHeatFile Heat, BellFile? Bell = null)
{
    /// <summary>What lighting it takes from the banks, in joules.</summary>
    public double LightEnergy => LightPulses * PulseEnergy;

    /// <summary>How long lighting it takes, in seconds: its pulses, at <see cref="Rate"/>.</summary>
    public double LightSeconds => LightPulses / Rate;

    /// <summary>What the drivers draw at <see cref="Rate"/>, and while it is lit, in watts.</summary>
    public double DriverPower => Rate * PulseEnergy;

    /// <summary>
    /// The thrust, in newtons. Neon takes a share of the same energy, so the exhaust
    /// gets slower and heavier, and the push grows with the root of its mass.
    /// </summary>
    /// <param name="rate">Pulses a second.</param>
    /// <param name="ratio">Kilograms of neon to one of pellets.</param>
    public double Thrust(double rate, double ratio) => rate * Pellet * Exhaust * Math.Sqrt(1 + ratio);

    /// <summary>The ratio that gives a thrust at <see cref="Rate"/>, or 0 where that takes no neon.</summary>
    /// <param name="newtons">The thrust.</param>
    public double RatioFor(double newtons)
    {
        double times = newtons / Thrust(Rate, 0);
        return Math.Max(0, times * times - 1);
    }
}

/// <summary>A part of the torch that takes a while to be ready.</summary>
/// <param name="Seconds">How long from nothing.</param>
/// <param name="CoolSeconds">How long until all of it is lost again without power.</param>
/// <param name="Power">What it draws while it is on.</param>
public sealed record WarmUpFile(double Seconds, double CoolSeconds, double Power);

/// <summary>What a torch leaves in the ship while it burns.</summary>
/// <param name="PulseHeat">What each pulse leaves behind.</param>
/// <param name="SteadyHeat">What comes on top while it burns at all, in watts.</param>
public sealed record TorchHeatFile(double PulseHeat, double SteadyHeat);

/// <summary>How a torch's bell heats up, which is for its glow alone: what it radiates away never comes into the ship.</summary>
/// <param name="Hot">What it settles at with the lever full, in kelvin. It goes with the fourth root of the rate.</param>
/// <param name="HeatSeconds">How long all but 1/e of the way to that takes.</param>
/// <param name="CoolSeconds">The same back down, once the torch is out.</param>
public sealed record BellFile(double Hot, double HeatSeconds, double CoolSeconds);

/// <summary>What a torch burns.</summary>
/// <param name="Neon">What thickens the exhaust. The candles burn it too.</param>
/// <param name="Pellets">The fuel.</param>
public sealed record TanksFile(TankFile Neon, TankFile Pellets);

/// <summary>One tank, or some that drain as one.</summary>
/// <param name="Capacity">What it holds when full.</param>
/// <param name="Contents">What is in it as the game begins, which the ship's mass counts.</param>
/// <param name="Reserve">What only a port with <c>reserve</c> may take. The torch leaves it for the candles to land on.</param>
public sealed record TankFile(double Capacity, double Contents, double Reserve = 0);
