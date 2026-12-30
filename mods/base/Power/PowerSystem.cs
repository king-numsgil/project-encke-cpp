using Encke.Base.Ports;

namespace Encke.Base.Power;

/// <summary>
/// The power of one ship: four banks, a battery to start them by, and two buses, with every
/// bank and load put on those by a knob of its own, and the ports that all else is connected by. It reads the
/// ship's knobs, sets its gauges, and turns a knob back itself when a breaker trips.
/// </summary>
/// <remarks>
/// <para>
/// The banks are superconducting rings, which must stay cold, and spend a little of
/// what they hold on their own cryocoolers. Their coils are never at risk here: the
/// breakers refuse what would warm one. A mistake costs time and nothing else.
/// </para>
/// <para>
/// To start: the battery, a bank to COOL until its leads are cold, which that has enough
/// for, and then the bank on a bus. Now this has power for avionics. The battery feeds no
/// bus itself, and rests while a bank does.
/// </para>
/// <para>
/// Nothing joins the buses, so a bus has what is put on it and no more. A load may be on
/// both, and then takes from each by what that can give. A bank gives only so much at once,
/// and the torch wants three to light, on one bus or over both.
/// </para>
/// <para>
/// What a port gives, as the lit torch's tap does, carries what its bus feeds and charges
/// the banks on it. It gives through those, since power that comes in pulses needs them to
/// be steady.
/// </para>
/// </remarks>
public sealed class PowerSystem
{
    // Of a bus: none.
    private const int Nowhere = -1;

    private sealed class Bank
    {
        public Knob Knob = null!;
        public double Charge;
        public double Leads;
        public double Draw;

        // The one it feeds, or nowhere.
        public int Bus = Nowhere;
        public Trip Trip;
    }

    private sealed class Bus
    {
        public double Load;
        public double Given;

        // How many are on it. It is dead without any.
        public int Banks;
    }

    private sealed class Port(string name, PowerPortFile file)
    {
        public PowerPortFile File { get; } = file;
        public PowerGauges Gauges { get; } = new(name);
        public Knob? Breaker;

        public bool IsOn(int bus) => Breaker is not { IsOn: false } && (File.Bus is { } wired ? (int)wired == bus : PowerNames.IsOnBus(Breaker!, bus));
    }

    private readonly PowerFile _file;
    private readonly Bank[] _banks;
    private readonly Bus[] _buses;
    private double _cells;
    private bool _cellsSpent;
    private Trip _cellsTrip;

    // The bus that what cools a bank's leads runs off, and that the battery is charged
    // from: the first with a bank, or nowhere, and then it is the battery that cools them.
    private int _firstBus = Nowhere;

    // What the battery gives, in watts.
    private double _fromCells;

    // Whether it has its knobs, which the first tick finds.
    private bool _found;
    private Knob _battery = null!;
    private Knob _reset = null!;
    private readonly Knob[] _avionics = new Knob[PowerNames.Avionics.Length];

    private readonly Port[] _ports;
    private readonly double _reserve;

    /// <summary>A power system as the game begins.</summary>
    /// <param name="file">What it is like, checked by <see cref="Check"/>.</param>
    /// <param name="ports">What is connected to its buses, by name, all of whose breakers the ship has.</param>
    /// <param name="reserve">What the banks must keep between them, in joules, to light the torch again: <see cref="PowerNames.Usable"/> is what is over it.</param>
    public PowerSystem(PowerFile file, IEnumerable<KeyValuePair<string, PowerPortFile>> ports, double reserve)
    {
        _file = file;
        _ports = [.. ports.Select(p => new Port(p.Key, p.Value))];
        _reserve = reserve;
        _cells = file.Cells.Charge;
        _banks = [.. file.Banks.Charge.Select(charge => new Bank { Charge = charge, Leads = file.Leads.Warm })];
        _buses = [.. Enumerable.Range(0, PowerNames.Buses).Select(_ => new Bus())];
    }

    /// <summary>What a save has of it: all that a tick starts from and does not work out again.</summary>
    /// <param name="Banks">Each bank.</param>
    /// <param name="Cells">What is in the battery, in joules.</param>
    /// <param name="CellsSpent">Whether it ran down, and rests until it is charged some.</param>
    /// <param name="CellsTrip">Why it cools no leads, if it does not.</param>
    public sealed record State([FixedCount] BankState[] Banks, double Cells, bool CellsSpent, Trip CellsTrip);

    /// <summary>A bank in a <see cref="State"/>.</summary>
    /// <param name="Charge">In joules.</param>
    /// <param name="Leads">How warm its leads are, in kelvin.</param>
    /// <param name="Bus">The bus it feeds, or null for none.</param>
    /// <param name="Trip">Why it is off, if it tripped.</param>
    public sealed record BankState(double Charge, double Leads, PowerBus? Bus, Trip Trip);

    /// <summary>How it is now, for a save.</summary>
    public State Save() => new(
        [.. _banks.Select(b => new BankState(b.Charge, b.Leads, b.Bus == Nowhere ? null : (PowerBus)b.Bus, b.Trip))], _cells, _cellsSpent, _cellsTrip);

    /// <summary>Goes on from a save. The ship's file may have changed since, and what no longer fits in a bank is lost.</summary>
    /// <param name="state">With as many banks as <see cref="Save"/> gives.</param>
    public void Restore(State state)
    {
        for (int i = 0; i < _banks.Length; ++i)
        {
            (double charge, _banks[i].Leads, PowerBus? bus, _banks[i].Trip) = state.Banks[i];
            _banks[i].Charge = Math.Clamp(charge, 0, _file.Banks.Capacity);
            _banks[i].Bus = bus is { } on ? (int)on : Nowhere;
        }
        _cells = Math.Clamp(state.Cells, 0, _file.Cells.Capacity);
        _cellsSpent = state.CellsSpent;
        _cellsTrip = state.CellsTrip;
    }

    /// <summary>Whether a ship's file makes sense: the numbers, and the knobs it has to have.</summary>
    /// <param name="file">Its power.</param>
    /// <param name="knobs">All of its knobs.</param>
    /// <exception cref="InvalidDataException">It does not.</exception>
    public static void Check(PowerFile file, IReadOnlyList<KnobPlan> knobs)
    {
        (CellsFile cells, BanksFile banks, LeadsFile leads, LoadsFile loads) = file;
        void Require(bool fine, string what)
        {
            if (!fine)
            {
                throw new InvalidDataException($"its power makes no sense: {what}");
            }
        }
        Require(cells.Reserve >= 0 && cells.Reserve < cells.Restart && cells.Restart <= cells.Capacity, "the cells' reserve, restart and capacity must rise in that order");
        Require(cells.Charge >= 0 && cells.Charge <= cells.Capacity, "the cells cannot hold their charge");
        Require(cells.MostOutput > 0 && cells.ChargeRate > 0, "the cells' most_output and charge_rate must be over 0");
        Require(banks.Capacity > 0 && banks.MostOutput > 0 && banks.Cryocooler >= 0,
            "the banks need a capacity and a most_output over 0, and a cryocooler that is not under 0");
        Require(banks.Charge.Length == PowerNames.Banks && banks.Charge.All(c => c >= 0 && c <= banks.Capacity), $"the banks' charge is {PowerNames.Banks} numbers, none over their capacity");
        Require(leads.Cold > 0 && leads.Cold < leads.Ready && leads.Ready < leads.Warm, "the leads' cold, ready and warm must rise in that order");
        Require(leads.CoolSeconds > 0 && leads.WarmSeconds > 0 && leads.Chiller >= 0, "the leads need times over 0, and a chiller that is not under 0");
        Require(loads.Essential >= 0 && loads.House >= 0 && loads.Avionics >= 0, "no load is under 0");

        foreach ((string name, string[] positions) in PowerNames.Knobs)
        {
            Require(knobs.FirstOrDefault(k => k.Name == name)?.Positions.SequenceEqual(positions) == true,
                $"it needs a knob \"{name}\" with the positions {string.Join(", ", positions)}");
        }
    }

    // The bus that a knob's position is named after.
    private static int BusOf(Knob knob) => knob.Position switch
    {
        PowerNames.BusA => 0,
        PowerNames.BusB => 1,
        _ => Nowhere,
    };

    private void Find(SimShip ship)
    {
        // There, or Check would have stopped the game.
        Knob Named(string name) => ship.Knob(name)!;
        _battery = Named(PowerNames.Battery);
        _reset = Named(PowerNames.Reset);
        foreach (Port port in _ports)
        {
            port.Breaker = port.File.Breaker is null ? null : Named(port.File.Breaker);
        }
        for (int i = 0; i < _banks.Length; ++i)
        {
            _banks[i].Knob = Named(PowerNames.Bank[i]);
        }
        for (int i = 0; i < _avionics.Length; ++i)
        {
            _avionics[i] = Named(PowerNames.Avionics[i]);
        }
    }

    /// <summary>Goes on by a tick of the <see cref="SystemClock"/>.</summary>
    /// <param name="ship">The same ship every time.</param>
    /// <param name="seconds">How long the tick is.</param>
    public void Tick(SimShip ship, double seconds)
    {
        if (!_found)
        {
            Find(ship);
            _found = true;
        }
        WorkBreakers(ship);
        CountBanks();
        UseCells(ship);
        AddLoads(ship);
        double intoCells = ChargeCells();
        AddSources(ship);
        SpendBanks(seconds);
        MoveLeads(seconds);

        CellsFile cells = _file.Cells;
        _cells = Math.Clamp(_cells + (intoCells - _fromCells) * seconds, 0, cells.Capacity);
        _cellsSpent = _cells <= cells.Reserve || (_cellsSpent && _cells < cells.Restart);

        SetGauges(ship);
    }

    // RESET, what is tripped, and the banks' breakers, which ask before they close.
    private void WorkBreakers(SimShip ship)
    {
        if (_reset.IsOn)
        {
            foreach (Bank bank in _banks)
            {
                bank.Trip = Trip.None;
            }
            _cellsTrip = Trip.None;
            ship.Turn(_reset, "OFF");
        }

        foreach (Bank bank in _banks)
        {
            int bus = BusOf(bank.Knob);
            if (bus != Nowhere && bank.Trip == Trip.None)
            {
                // One that feeds already goes over to the other bus as it is.
                bank.Trip = bank.Charge <= 0 ? Trip.Empty : bank.Bus != Nowhere || bank.Leads <= _file.Leads.Ready ? Trip.None : Trip.HotLeads;
            }
            if (bank.Trip != Trip.None)
            {
                ship.Turn(bank.Knob, "OFF");
                bus = Nowhere;
            }
            bank.Bus = bus;
        }
    }

    private void CountBanks()
    {
        _firstBus = Nowhere;
        for (int i = 0; i < _buses.Length; ++i)
        {
            _buses[i].Banks = 0;
            foreach (Bank bank in _banks)
            {
                _buses[i].Banks += bank.Bus == i ? 1 : 0;
            }
            _firstBus = _firstBus == Nowhere && _buses[i].Banks > 0 ? i : _firstBus;
        }
    }

    // The battery: while no bank is on a bus, it keeps the panels lit and cools the leads of
    // those at COOL. Too many of them trip it, and until RESET it cools none.
    private void UseCells(SimShip ship)
    {
        _fromCells = 0;
        if (!_battery.IsOn || _cellsSpent || _firstBus != Nowhere)
        {
            return;
        }
        double wanted = _file.Loads.Essential;
        foreach (Bank bank in _banks)
        {
            wanted += bank.Knob.Position == PowerNames.BankCools ? _file.Leads.Chiller : 0;
        }
        if (wanted > _file.Cells.MostOutput)
        {
            _cellsTrip = Trip.Overload;
        }
        if (_cellsTrip == Trip.None)
        {
            _fromCells = wanted;
            return;
        }
        foreach (Bank bank in _banks)
        {
            if (bank.Knob.Position == PowerNames.BankCools)
            {
                ship.Turn(bank.Knob, "OFF");
            }
        }
    }

    // The most a bus can give at once.
    private double LimitOf(int bus) => _buses[bus].Banks * _file.Banks.MostOutput;

    private bool HasPower(Port port, int bus) => port.IsOn(bus) && _buses[bus].Banks > 0;

    // The most that a port's buses can give it at once.
    private double LimitOf(Port port)
    {
        double limit = 0;
        for (int i = 0; i < _buses.Length; ++i)
        {
            limit += HasPower(port, i) ? LimitOf(i) : 0;
        }
        return limit;
    }

    // What the ports give, each to its buses by the banks on them. Only banks can take it in.
    private void AddSources(SimShip ship)
    {
        foreach (Bus bus in _buses)
        {
            bus.Given = 0;
        }
        foreach (Port port in _ports)
        {
            double all = LimitOf(port);
            for (int i = 0; i < _buses.Length; ++i)
            {
                if (HasPower(port, i))
                {
                    _buses[i].Given += Math.Max(0, ship.Gauge(port.Gauges.Gives)!.Value) * (LimitOf(i) / all);
                }
            }
        }
    }

    // Each bus's load.
    private void AddLoads(SimShip ship)
    {
        LoadsFile loads = _file.Loads;
        for (int i = 0; i < _buses.Length; ++i)
        {
            Bus bus = _buses[i];
            bus.Load = 0;
            if (bus.Banks == 0)
            {
                continue;
            }
            bus.Load = loads.Essential + loads.House;
            foreach (Knob avionics in _avionics)
            {
                bus.Load += BusOf(avionics) == i ? loads.Avionics : 0;
            }
            foreach (Port port in _ports)
            {
                // One on both buses takes from each by what that can give, so that no
                // bank is asked for more than another.
                bus.Load += HasPower(port, i) ? Math.Max(0, ship.Gauge(port.Gauges.Draw)!.Value) * (LimitOf(i) / LimitOf(port)) : 0;
            }
            foreach (Bank bank in _banks)
            {
                bus.Load += _firstBus == i && bank.Knob.Position == PowerNames.BankCools ? _file.Leads.Chiller : 0;
            }
        }
    }

    // What goes into the battery. While it is on, from a bus that has a bank; and one that
    // is spent gets enough from a ring to try again, or a ship left on her battery could
    // never be started.
    private double ChargeCells()
    {
        foreach (Bank bank in _banks)
        {
            bank.Draw = _file.Banks.Cryocooler;
        }
        if (_cells < _file.Cells.Capacity && _battery.IsOn && _firstBus != Nowhere)
        {
            _buses[_firstBus].Load += _file.Cells.ChargeRate;
            return _file.Cells.ChargeRate;
        }
        if (_cellsSpent)
        {
            foreach (Bank bank in _banks)
            {
                if (bank.Charge > 0)
                {
                    bank.Draw += _file.Cells.ChargeRate;
                    return _file.Cells.ChargeRate;
                }
            }
        }
        return 0;
    }

    // Every bank on a bus gives an equal part of its load. What the ports give
    // takes that over, and fills those banks with what is left.
    private void SpendBanks(double seconds)
    {
        for (int i = 0; i < _buses.Length; ++i)
        {
            double load = Math.Max(0, _buses[i].Load - _buses[i].Given);
            foreach (Bank bank in _banks)
            {
                bank.Draw += bank.Bus == i ? load / _buses[i].Banks : 0;
            }
        }
        for (int i = 0; i < _buses.Length; ++i)
        {
            FillBanks(i, Math.Max(0, _buses[i].Given - _buses[i].Load), seconds);
        }
        foreach (Bank bank in _banks)
        {
            bank.Charge = Math.Clamp(bank.Charge - bank.Draw * seconds, 0, _file.Banks.Capacity);
        }
    }

    // Those on a bus, in equal parts, but what a full bank does not take goes to the
    // others, and what it spends is made up.
    private void FillBanks(int bus, double spare, double seconds)
    {
        double Room(Bank bank) => (_file.Banks.Capacity - bank.Charge) / seconds + bank.Draw;
        for (int round = 0; round < _banks.Length && spare > 0; ++round)
        {
            int taking = 0;
            foreach (Bank bank in _banks)
            {
                taking += bank.Bus == bus && Room(bank) > 0 ? 1 : 0;
            }
            double share = taking > 0 ? spare / taking : 0;
            foreach (Bank bank in _banks)
            {
                double takes = bank.Bus == bus ? Math.Min(share, Math.Max(0, Room(bank))) : 0;
                bank.Draw -= takes;
                spare -= takes;
            }
        }
    }

    // COOL cools them, off a bus or the battery. A bank that feeds a bus keeps its own cold.
    private void MoveLeads(double seconds)
    {
        LeadsFile leads = _file.Leads;
        bool chilled = _firstBus != Nowhere || (_battery.IsOn && !_cellsSpent);
        foreach (Bank bank in _banks)
        {
            bool cooled = bank.Bus != Nowhere || (bank.Knob.Position == PowerNames.BankCools && chilled);
            double way = 1 - Math.Exp(-seconds / (cooled ? leads.CoolSeconds : leads.WarmSeconds));
            bank.Leads += ((cooled ? leads.Cold : leads.Warm) - bank.Leads) * way;
        }
    }

    private void SetGauges(SimShip ship)
    {
        double charge = 0;
        for (int i = 0; i < _banks.Length; ++i)
        {
            Bank bank = _banks[i];
            charge += bank.Charge;
            ship.SetGauge(PowerNames.BankCharge[i], bank.Charge);
            ship.SetGauge(PowerNames.BankLeads[i], bank.Leads);
            ship.SetGauge(PowerNames.BankReady[i], bank.Leads <= _file.Leads.Ready ? 1 : 0);
            ship.SetGauge(PowerNames.BankTrip[i], (int)bank.Trip);
        }
        foreach (Port port in _ports)
        {
            SetGauges(ship, port);
        }
        double load = 0;
        double given = 0;
        for (int i = 0; i < _buses.Length; ++i)
        {
            load += _buses[i].Load;
            given += _buses[i].Given;
            ship.SetGauge(PowerNames.BusLimit[i], LimitOf(i));
            ship.SetGauge(PowerNames.BusLasts[i], LastsOf(i));
        }
        bool live = false;
        foreach (Knob avionics in _avionics)
        {
            int bus = BusOf(avionics);
            live |= bus != Nowhere && _buses[bus].Banks > 0;
        }
        ship.SetGauge(PowerNames.Given, given);
        ship.SetGauge(PowerNames.BankCapacity, _file.Banks.Capacity);
        ship.SetGauge(PowerNames.CellsCharge, _cells / _file.Cells.Capacity);
        ship.SetGauge(PowerNames.CellsTrip, (int)_cellsTrip);
        ship.SetGauge(PowerNames.CellsLasts, _fromCells > 0 ? Math.Max(0, _cells - _file.Cells.Reserve) / _fromCells : 0);
        ship.SetGauge(PowerNames.Draw, load + _fromCells + _banks.Length * _file.Banks.Cryocooler);
        ship.SetGauge(PowerNames.Usable, Math.Max(0, charge - _reserve));
        ship.SetGauge(PowerNames.AvionicsLive, live ? 1 : 0);
    }

    // How long a bus's banks last, until they are empty.
    private double LastsOf(int bus)
    {
        double charge = 0;
        double spent = 0;
        foreach (Bank bank in _banks)
        {
            if (bank.Bus == bus)
            {
                charge += bank.Charge;
                spent += bank.Draw;
            }
        }
        return spent > 0 ? charge / spent : 0;
    }

    // What a port has behind it, on all the buses it is on.
    private void SetGauges(SimShip ship, Port port)
    {
        double all = 0;
        double emptiest = double.MaxValue;
        foreach (Bank bank in _banks)
        {
            if (bank.Bus != Nowhere && HasPower(port, bank.Bus))
            {
                all += bank.Charge;
                emptiest = Math.Min(emptiest, bank.Charge);
            }
        }
        ship.SetGauge(port.Gauges.Feed, LimitOf(port));
        ship.SetGauge(port.Gauges.Banks, all);
        ship.SetGauge(port.Gauges.Emptiest, emptiest < double.MaxValue ? emptiest : 0);
    }
}
