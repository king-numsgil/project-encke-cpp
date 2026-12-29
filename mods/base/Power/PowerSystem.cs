namespace Encke.Base.Power;

/// <summary>
/// The power of one ship: four banks and the cells, two buses that they feed, and a
/// tie to join those. It reads the ship's knobs, sets its gauges, and turns a knob
/// back itself when a breaker trips.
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
/// Once lit, its tap carries what bus A feeds and charges the banks on it. It gives
/// through those, since power that comes in pulses needs them to be steady.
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
        public Supply Supply;
        public Trip Trip;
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

    // Null on a ship without that engine.
    private Knob? _torch;
    private Knob? _candles;

    private readonly double _reserve;

    /// <summary>A power system as the game begins.</summary>
    /// <param name="file">What it is like, checked by <see cref="Check"/>.</param>
    /// <param name="reserve">What the banks must keep between them, in joules, to light the torch again: <see cref="PowerNames.Usable"/> is what is over it.</param>
    public PowerSystem(PowerFile file, double reserve)
    {
        _file = file;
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
        _torch = ship.Knob(PowerNames.Torch);
        _candles = ship.Knob(PowerNames.Candles);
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
        SpendBanks(TorchHasPower ? ship.Gauge(PowerNames.TorchTap)!.Value : 0, seconds);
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

    // The torch asks more than the cells ever give, so its breaker does not take from them.
    private bool TorchHasPower => _torch is { IsOn: true } &&_buses[0].Supply == Supply.Banks;

    // Nor do the candles', on the other bus.
    private bool CandlesHavePower => _candles is { IsOn: true } &&_buses[1].Supply == Supply.Banks;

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
            bus.Load = loads.Essential + (bus.Avionics.IsOn ? loads.Avionics : 0) + (bus.Supply == Supply.Banks ? loads.House : 0)
                + ship.Gauge(PowerNames.BusCooling[i])!.Value + (i == 0 && TorchHasPower ? ship.Gauge(PowerNames.TorchDraw)!.Value : 0)
                + (i == 1 && CandlesHavePower ? ship.Gauge(PowerNames.CandleDraw)!.Value : 0);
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

    // Every bank that feeds a bus gives an equal part of its load. The torch's tap takes
    // over bus A's, and fills those banks with what it has left.
    private void SpendBanks(double tap, double seconds)
    {
        for (int i = 0; i < _buses.Length; ++i)
        {
            double load = Math.Max(0, _buses[i].Load - (i == 0 ? tap : 0));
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
        FillBanks(Math.Max(0, tap - _buses[0].Load), seconds);
        foreach (Bank bank in _banks)
        {
            bank.Charge = Math.Clamp(bank.Charge - bank.Draw * seconds, 0, _file.Banks.Capacity);
        }
    }

    // In equal parts, but what a full bank does not take goes to the others, and what
    // it spends is made up.
    private void FillBanks(double spare, double seconds)
    {
        double Room(Bank bank) => (_file.Banks.Capacity - bank.Charge) / seconds + bank.Draw;
        for (int round = 0; round < _banks.Length && spare > 0; ++round)
        {
            int taking = 0;
            foreach (Bank bank in _banks)
            {
                taking += Feeds(bank, 0) && Room(bank) > 0 ? 1 : 0;
            }
            double share = taking > 0 ? spare / taking : 0;
            foreach (Bank bank in _banks)
            {
                double takes = Feeds(bank, 0) ? Math.Min(share, Math.Max(0, Room(bank))) : 0;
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
        double behindTorch = 0;
        double behindCandles = double.MaxValue;
        for (int i = 0; i < _banks.Length; ++i)
        {
            Bank bank = _banks[i];
            behindTorch += TorchHasPower && Feeds(bank, 0) ? bank.Charge : 0;
            behindCandles = Feeds(bank, 1) ? Math.Min(behindCandles, bank.Charge) : behindCandles;
            charge += bank.Charge;
            spent += bank.Draw;
            ship.SetGauge(PowerNames.BankCharge[i], bank.Charge);
            ship.SetGauge(PowerNames.BankLeads[i], bank.Leads);
            ship.SetGauge(PowerNames.BankReady[i], bank.Leads <= _file.Leads.Ready ? 1 : 0);
            ship.SetGauge(PowerNames.BankTrip[i], (int)bank.Trip);
        }
        double load = 0;
        bool avionics = false;
        for (int i = 0; i < _buses.Length; ++i)
        {
            avionics |= _buses[i].Supply != Supply.None && _buses[i].Avionics.IsOn;
            load += _buses[i].Load;
            ship.SetGauge(PowerNames.BusSupply[i], (int)_buses[i].Supply);
            ship.SetGauge(PowerNames.BusTrip[i], (int)_buses[i].Trip);
            ship.SetGauge(PowerNames.BusLimit[i], LimitOf(i));
        }
        ship.SetGauge(PowerNames.TorchFeed, TorchHasPower ? LimitOf(0) : 0);
        ship.SetGauge(PowerNames.TorchBanks, behindTorch);
        ship.SetGauge(PowerNames.CandleFeed, CandlesHavePower ? LimitOf(1) : 0);
        ship.SetGauge(PowerNames.CandleBank, CandlesHavePower ? behindCandles : 0);
        double usable = Math.Max(0, charge - _reserve);
        ship.SetGauge(PowerNames.BankCapacity, _file.Banks.Capacity);
        ship.SetGauge(PowerNames.CellsCharge, _cells / _file.Cells.Capacity);
        ship.SetGauge(PowerNames.Draw, load + _banks.Length * _file.Banks.Cryocooler);
        ship.SetGauge(PowerNames.Usable, usable);
        ship.SetGauge(PowerNames.Lasts, spent > 0 ? usable / spent : 0);
        ship.SetGauge(PowerNames.AvionicsLive, avionics ? 1 : 0);
    }
}
