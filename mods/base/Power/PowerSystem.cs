using Encke.Base.Ports;

namespace Encke.Base.Power;

/// <summary>
/// The power of one ship: four banks and the cells, two buses that they feed, a
/// tie to join those, and the ports that all else is connected by. It reads the ship's
/// knobs, sets its gauges, and turns a knob back itself when a breaker trips.
/// </summary>
/// <remarks>
/// <para>
/// The banks are superconducting rings, which must stay cold, and spend a little of
/// what they hold on their own cryocoolers. Their coils are never at risk here: the
/// breakers refuse what would warm one. A mistake costs time and nothing else.
/// </para>
/// <para>
/// To start: the battery, a bus, which the cells can feed one of and little more, a
/// bank on that bus to PRE until its leads are cold, then ON. Now the bus has power
/// for its avionics, and the cells are free to do the same for the other.
/// </para>
/// <para>
/// A bank gives only so much at once. The torch, on bus A, wants more to light than
/// that side's two have, so the tie must bring it the other side's as well.
/// </para>
/// <para>
/// What a port gives, as the lit torch's tap does, carries what its bus feeds and charges
/// the banks on it. It gives through those, since power that comes in pulses needs them to
/// be steady.
/// </para>
/// </remarks>
public sealed class PowerSystem
{
    private sealed class Bank
    {
        public Knob Knob = null!;
        public int Bus;
        public double Charge;
        public double Leads;
        public double Draw;
        public bool Closed;
        public Trip Trip;
    }

    private sealed class Bus
    {
        public Knob Feed = null!;
        public Knob Avionics = null!;
        public double Load;
        public double Given;
        public Supply Supply;
        public Trip Trip;
    }

    private sealed class Port(string name, PowerPortFile file)
    {
        public PowerPortFile File { get; } = file;
        public PowerGauges Gauges { get; } = new(name);
        public int Bus { get; } = (int)file.Bus;
        public Knob? Breaker;
    }

    private readonly PowerFile _file;
    private readonly Bank[] _banks;
    private readonly Bus[] _buses;
    private double _cells;
    private bool _cellsSpent;

    // Whether it has its knobs, which the first tick finds.
    private bool _found;
    private Knob _battery = null!;
    private Knob _tie = null!;
    private Knob _reset = null!;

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
        _banks = [.. file.Banks.Charge.Select((charge, i) => new Bank { Bus = i % PowerNames.Buses, Charge = charge, Leads = file.Leads.Warm })];
        _buses = [.. Enumerable.Range(0, PowerNames.Buses).Select(_ => new Bus())];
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

    private void Find(SimShip ship)
    {
        // There, or Check would have stopped the game.
        Knob Named(string name) => ship.Knob(name)!;
        _battery = Named(PowerNames.Battery);
        _tie = Named(PowerNames.Tie);
        _reset = Named(PowerNames.Reset);
        foreach (Port port in _ports)
        {
            port.Breaker = port.File.Breaker is null ? null : Named(port.File.Breaker);
        }
        for (int i = 0; i < _banks.Length; ++i)
        {
            _banks[i].Knob = Named(PowerNames.Bank[i]);
        }
        for (int i = 0; i < _buses.Length; ++i)
        {
            _buses[i].Feed = Named(PowerNames.Bus[i]);
            _buses[i].Avionics = Named(PowerNames.Avionics[i]);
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
        FindSupplies();
        double fromCells = AddLoads(ship);
        if (fromCells > _file.Cells.MostOutput)
        {
            // Too much for the cells: every bus they feed goes dark. What the
            // banks feed knows nothing of it.
            foreach (Bus bus in _buses)
            {
                if (bus.Supply == Supply.Cells && bus.Feed.IsOn)
                {
                    bus.Trip = Trip.Overload;
                    ship.Turn(bus.Feed, "OFF");
                }
            }
            FindSupplies();
            fromCells = AddLoads(ship);
        }

        double intoCells = ChargeCells(fromCells);
        AddSources(ship);
        SpendBanks(seconds);
        MoveLeads(seconds);

        CellsFile cells = _file.Cells;
        _cells = Math.Clamp(_cells + (intoCells - fromCells) * seconds, 0, cells.Capacity);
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
            foreach (Bus bus in _buses)
            {
                bus.Trip = Trip.None;
            }
            ship.Turn(_reset, "OFF");
        }

        foreach (Bus bus in _buses)
        {
            if (bus.Trip != Trip.None)
            {
                ship.Turn(bus.Feed, "OFF");
            }
        }
        foreach (Bank bank in _banks)
        {
            bool on = bank.Knob.Position == "ON";
            if (on && bank.Trip == Trip.None)
            {
                bank.Trip = bank.Charge <= 0 ? Trip.Empty : bank.Closed || bank.Leads <= _file.Leads.Ready ? Trip.None : Trip.HotLeads;
            }
            if (bank.Trip != Trip.None)
            {
                ship.Turn(bank.Knob, "OFF");
                on = false;
            }
            bank.Closed = on;
        }
    }

    private bool Tied => _tie.IsOn;

    // Whether a bank feeds a bus: through its own bus's feed, and the tie for the other.
    private bool Feeds(Bank bank, int bus) => bank.Closed && _buses[bank.Bus].Feed.IsOn && (bank.Bus == bus || Tied);

    private void FindSupplies()
    {
        for (int i = 0; i < _buses.Length; ++i)
        {
            bool fed = _buses[i].Feed.IsOn || (Tied && _buses[^(i + 1)].Feed.IsOn);
            Supply supply = fed && _battery.IsOn && !_cellsSpent ? Supply.Cells : Supply.None;
            foreach (Bank bank in _banks)
            {
                supply = Feeds(bank, i) ? Supply.Banks : supply;
            }
            _buses[i].Supply = supply;
        }
    }

    // The most a bus can give at once.
    private double LimitOf(int bus)
    {
        double limit = _buses[bus].Supply == Supply.Cells ? _file.Cells.MostOutput : 0;
        foreach (Bank bank in _banks)
        {
            limit += Feeds(bank, bus) ? _file.Banks.MostOutput : 0;
        }
        return limit;
    }

    // An engine asks more than the cells ever give, so most ports do not take from those.
    private bool HasPower(Port port) => port.Breaker is null or { IsOn: true } && _buses[port.Bus].Supply switch
    {
        Supply.Banks => true,
        Supply.Cells => port.File.Cells,
        _ => false,
    };

    // What the ports give, each to its bus. Only banks can take it in.
    private void AddSources(SimShip ship)
    {
        foreach (Bus bus in _buses)
        {
            bus.Given = 0;
        }
        foreach (Port port in _ports)
        {
            Bus bus = _buses[port.Bus];
            bus.Given += bus.Supply == Supply.Banks && HasPower(port) ? Math.Max(0, ship.Gauge(port.Gauges.Gives)!.Value) : 0;
        }
    }

    // Each bus's load. Returns what the cells give of it.
    private double AddLoads(SimShip ship)
    {
        LoadsFile loads = _file.Loads;
        double fromCells = 0;
        for (int i = 0; i < _buses.Length; ++i)
        {
            Bus bus = _buses[i];
            bus.Load = 0;
            if (bus.Supply == Supply.None)
            {
                continue;
            }
            bus.Load = loads.Essential + (bus.Avionics.IsOn ? loads.Avionics : 0) + (bus.Supply == Supply.Banks ? loads.House : 0);
            foreach (Port port in _ports)
            {
                bus.Load += port.Bus == i && HasPower(port) ? Math.Max(0, ship.Gauge(port.Gauges.Draw)!.Value) : 0;
            }
            foreach (Bank bank in _banks)
            {
                bus.Load += bank.Bus == i && bank.Knob.Position == "PRE" ? _file.Leads.Chiller : 0;
            }
            fromCells += bus.Supply == Supply.Cells ? bus.Load : 0;
        }
        return fromCells;
    }

    // What goes into the cells. From a bus if the banks feed one; and cells that are
    // spent, with nothing on them, get enough from a ring to try again, or a ship
    // left on her battery could never be started.
    private double ChargeCells(double fromCells)
    {
        foreach (Bank bank in _banks)
        {
            bank.Draw = _file.Banks.Cryocooler;
        }
        if (_battery.IsOn && _cells < _file.Cells.Capacity)
        {
            foreach (Bus bus in _buses)
            {
                if (bus.Supply == Supply.Banks)
                {
                    bus.Load += _file.Cells.ChargeRate;
                    return _file.Cells.ChargeRate;
                }
            }
        }
        if (_cellsSpent && fromCells == 0)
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

    // Every bank that feeds a bus gives an equal part of its load. What the ports give
    // takes that over, and fills those banks with what is left.
    private void SpendBanks(double seconds)
    {
        for (int i = 0; i < _buses.Length; ++i)
        {
            double load = Math.Max(0, _buses[i].Load - _buses[i].Given);
            int feeding = 0;
            foreach (Bank bank in _banks)
            {
                feeding += Feeds(bank, i) ? 1 : 0;
            }
            foreach (Bank bank in _banks)
            {
                bank.Draw += Feeds(bank, i) ? load / feeding : 0;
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

    // Those that feed a bus, in equal parts, but what a full bank does not take goes to the
    // others, and what it spends is made up.
    private void FillBanks(int bus, double spare, double seconds)
    {
        double Room(Bank bank) => (_file.Banks.Capacity - bank.Charge) / seconds + bank.Draw;
        for (int round = 0; round < _banks.Length && spare > 0; ++round)
        {
            int taking = 0;
            foreach (Bank bank in _banks)
            {
                taking += Feeds(bank, bus) && Room(bank) > 0 ? 1 : 0;
            }
            double share = taking > 0 ? spare / taking : 0;
            foreach (Bank bank in _banks)
            {
                double takes = Feeds(bank, bus) ? Math.Min(share, Math.Max(0, Room(bank))) : 0;
                bank.Draw -= takes;
                spare -= takes;
            }
        }
    }

    // PRE cools them from the bus. A bank that is on keeps its own cold.
    private void MoveLeads(double seconds)
    {
        LeadsFile leads = _file.Leads;
        foreach (Bank bank in _banks)
        {
            bool cooled = bank.Closed || (bank.Knob.Position == "PRE" && _buses[bank.Bus].Supply != Supply.None);
            double way = 1 - Math.Exp(-seconds / (cooled ? leads.CoolSeconds : leads.WarmSeconds));
            bank.Leads += ((cooled ? leads.Cold : leads.Warm) - bank.Leads) * way;
        }
    }

    private void SetGauges(SimShip ship)
    {
        double charge = 0;
        double spent = 0;
        for (int i = 0; i < _banks.Length; ++i)
        {
            Bank bank = _banks[i];
            charge += bank.Charge;
            spent += bank.Draw;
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
        bool avionics = false;
        for (int i = 0; i < _buses.Length; ++i)
        {
            avionics |= _buses[i].Supply != Supply.None && _buses[i].Avionics.IsOn;
            load += _buses[i].Load;
            given += _buses[i].Given;
            ship.SetGauge(PowerNames.BusSupply[i], (int)_buses[i].Supply);
            ship.SetGauge(PowerNames.BusTrip[i], (int)_buses[i].Trip);
            ship.SetGauge(PowerNames.BusLimit[i], LimitOf(i));
        }
        ship.SetGauge(PowerNames.Given, given);
        double usable = Math.Max(0, charge - _reserve);
        ship.SetGauge(PowerNames.BankCapacity, _file.Banks.Capacity);
        ship.SetGauge(PowerNames.CellsCharge, _cells / _file.Cells.Capacity);
        ship.SetGauge(PowerNames.Draw, load + _banks.Length * _file.Banks.Cryocooler);
        ship.SetGauge(PowerNames.Usable, usable);
        ship.SetGauge(PowerNames.Lasts, spent > 0 ? usable / spent : 0);
        ship.SetGauge(PowerNames.AvionicsLive, avionics ? 1 : 0);
    }

    // What a port has behind it.
    private void SetGauges(SimShip ship, Port port)
    {
        bool powered = HasPower(port);
        double all = 0;
        double emptiest = double.MaxValue;
        foreach (Bank bank in _banks)
        {
            if (powered && Feeds(bank, port.Bus))
            {
                all += bank.Charge;
                emptiest = Math.Min(emptiest, bank.Charge);
            }
        }
        ship.SetGauge(port.Gauges.Feed, powered ? LimitOf(port.Bus) : 0);
        ship.SetGauge(port.Gauges.Banks, all);
        ship.SetGauge(port.Gauges.Emptiest, emptiest < double.MaxValue ? emptiest : 0);
    }
}
