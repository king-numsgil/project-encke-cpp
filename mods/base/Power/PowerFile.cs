namespace Encke.Base.Power;

// How a ship's power is written in its file, under "power".
// ships/vera_rubin.json says what each key is for. Energy is in joules, power in
// watts, temperature in kelvin and time in seconds.

/// <summary>What a ship's power system is like: four banks on two buses, and cells to start them by.</summary>
/// <param name="Cells">The emergency battery.</param>
/// <param name="Banks">The superconducting rings that store her energy.</param>
/// <param name="Leads">What joins a ring to its bus.</param>
/// <param name="Loads">What the buses feed.</param>
/// <param name="RelightReserve">What the banks must keep between them to light the torch again.</param>
public sealed record PowerFile(CellsFile Cells, BanksFile Banks, LeadsFile Leads, LoadsFile Loads, double RelightReserve);

/// <summary>The emergency battery.</summary>
/// <param name="Capacity">What it holds.</param>
/// <param name="Charge">What is in it as the game begins.</param>
/// <param name="MostOutput">More than this browns out every bus it feeds.</param>
/// <param name="Reserve">Down to this it lets go of the buses, and keeps the rest for the panel and the breakers.</param>
/// <param name="Restart">Back up to this it takes them again.</param>
/// <param name="ChargeRate">What it takes from the banks to fill up.</param>
public sealed record CellsFile(double Capacity, double Charge, double MostOutput, double Reserve, double Restart, double ChargeRate);

/// <summary>The four banks, all alike.</summary>
/// <param name="Capacity">What each holds.</param>
/// <param name="Charge">What is in each as the game begins, four numbers.</param>
/// <param name="Cryocooler">What each spends on keeping itself cold, always, from its own charge.</param>
/// <param name="MostOutput">The most that the leads of each carry.</param>
public sealed record BanksFile(double Capacity, double[] Charge, double Cryocooler, double MostOutput);

/// <summary>The current leads of a bank. They are left warm while it is off, and must be cold to carry its current.</summary>
/// <param name="Warm">What they warm up to.</param>
/// <param name="Cold">What they cool down to.</param>
/// <param name="Ready">The warmest a bank may be switched on at.</param>
/// <param name="CoolSeconds">How long cooling takes to close all but 1/e of the way.</param>
/// <param name="WarmSeconds">The same for warming up.</param>
/// <param name="Chiller">What cooling them takes from the bus.</param>
public sealed record LeadsFile(double Warm, double Cold, double Ready, double CoolSeconds, double WarmSeconds, double Chiller);

/// <summary>What each of the two buses feeds.</summary>
/// <param name="Essential">Always, while it is live.</param>
/// <param name="House">The rest of the ship, which only the banks can feed.</param>
/// <param name="Avionics">While they are switched on.</param>
/// <param name="TorchStart">What the torch's drivers must be able to draw from bus A for it to light.</param>
public sealed record LoadsFile(double Essential, double House, double Avionics, double TorchStart);
