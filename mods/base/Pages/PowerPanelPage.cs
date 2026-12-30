using Encke.Base.Drive;
using Encke.Base.Power;

namespace Encke.Base.Pages;

/// <summary>
/// The panel a ship with power is started from: on the left the banks that feed the two
/// buses, and what is in the battery, and on the right what the buses feed. A bank or a load
/// has a button for either bus. The drives can be on both at once, and the rest on one. For a large control panel, 0.28 by 0.2 m, with tabs.
/// </summary>
internal sealed class PowerPanelPage : IDisplayPage
{
    // A finger wants 2 cm, which is 51 units on a panel 0.2 m high.
    private const float ButtonHeight = 52;
    private const float ButtonText = 24;
    private const float Edge = 3;
    private const float Label = 20;
    private const float Reading = 25;

    // Six rows on either side, which fill the page.
    private const float Rows = 28;
    private const float Row = 56;
    private const float Foot = 372;

    // The left half: a source's readings, and its buttons.
    private const float Left = 14;
    private const float Readings = 44;
    private const float CellsBar = 116;
    private const float CellsBarWidth = 100;
    private const float SourcesEnd = 387;
    private const float SecondBus = 200;
    private const float Divider = 396;

    // The right half: a load's name, and its buttons.
    private const float Names = 406;
    private const float LoadFoot = 566;
    private const float LoadFootWidth = 138;

    // What there is of buttons on either side: OFF and the buses line up from row to row.
    private const float BusWidth = 52;
    private const float OffWidth = 56;
    private const float CoolWidth = 62;
    private static readonly (float X, float Width)[] s_bank = [(150, OffWidth), (211, CoolWidth), (278, BusWidth), (335, BusWidth)];
    private static readonly (float X, float Width)[] s_load = [(537, OffWidth), (598, BusWidth), (655, BusWidth)];

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        canvas.Text(Left, 4, "SOURCES", Label, Style.Dim);
        canvas.Text(Names, 4, "LOADS", Label, Style.Dim);
        canvas.Line(Divider, 8, Divider, Foot - 6, 2, Style.Dim);

        for (int bank = 0; bank < PowerNames.Banks; ++bank)
        {
            Bank(canvas, in ship, bank, RowAt(bank));
        }
        Battery(canvas, in ship, RowAt(4));
        Bus(canvas, in ship, 0, "BUS A", Left);
        Bus(canvas, in ship, 1, "BUS B", SecondBus);

        // The game stops a ship with power that lacks a knob of its own; one without an
        // engine has an empty row for it.
        Torch(canvas, in ship, RowAt(0));
        if (ship.Knob(CandleNames.Breaker) is { } candles)
        {
            canvas.Text(Names, RowAt(1) + (ButtonHeight - Label) / 2, candles.Label, Label, Style.Text);
            Boxes(canvas, in ship, RowAt(1), candles, true);
        }
        Absent(canvas, RowAt(2), "FOLD");
        Absent(canvas, RowAt(3), "SLIPSPACE");
        for (int i = 0; i < PowerNames.Avionics.Length; ++i)
        {
            if (ship.Knob(PowerNames.Avionics[i]) is { } avionics)
            {
                Avionics(canvas, in ship, RowAt(4 + i), avionics);
            }
        }
        Totals(canvas, in ship);
    }

    private static float RowAt(int row) => Rows + row * Row;

    // One for each position, of which the one it is in is `lit`.
    private static void Buttons(DisplayCanvas canvas, (float X, float Width)[] places, float y, Knob? knob, Colour lit)
    {
        for (int i = 0; knob is not null && i < knob.Positions.Count && i < places.Length; ++i)
        {
            KnobButton.Draw(canvas, places[i].X, y, places[i].Width, ButtonHeight, Edge, ButtonText, knob, i, i == 0 ? KnobButton.Off : lit);
        }
    }

    private static void Bank(DisplayCanvas canvas, in ShipInstruments ship, int bank, float y)
    {
        Knob? knob = ship.Knob(PowerNames.Bank[bank]);
        double charge = PowerFormat.Read(in ship, PowerNames.BankCharge[bank]);
        double leads = PowerFormat.Read(in ship, PowerNames.BankLeads[bank]);
        bool ready = PowerFormat.Read(in ship, PowerNames.BankReady[bank]) > 0;
        var trip = (Trip)PowerFormat.Read(in ship, PowerNames.BankTrip[bank]);

        canvas.Text(Left, y + 7, $"{bank + 1}", 38, Style.Text);
        canvas.Text(Readings, y, $"{charge / 1e9:F2} GJ", Reading, Style.Text);
        if (trip != Trip.None)
        {
            canvas.Text(Readings, y + 28, PowerFormat.NameOf(trip), Label, Style.Warning);
        }
        else
        {
            canvas.Text(Readings, y + 27, $"{leads:F0} K", Reading, ready ? Style.Good : Style.Dim);
        }
        // COOL goes from orange to green as the leads get cold: a bus may follow.
        Buttons(canvas, s_bank, y, knob, ready ? Style.Good : Style.Warning);
    }

    // Its switch is on the armrest. Orange while it gives, with how long it can.
    private static void Battery(DisplayCanvas canvas, in ShipInstruments ship, float y)
    {
        double charge = PowerFormat.Read(in ship, PowerNames.CellsCharge);
        double lasts = PowerFormat.Read(in ship, PowerNames.CellsLasts);
        var trip = (Trip)PowerFormat.Read(in ship, PowerNames.CellsTrip);
        float text = y + (ButtonHeight - Reading) / 2;
        canvas.Text(Left, y + (ButtonHeight - Label) / 2, "BATTERY", Label, Style.Text);
        canvas.Rectangle(CellsBar, y + 14, CellsBarWidth * (float)Math.Clamp(charge, 0, 1), 24, lasts > 0 ? Style.Warning : Style.Dim);
        canvas.Outline(CellsBar, y + 14, CellsBarWidth, 24, 2, Style.Dim);
        if (trip != Trip.None)
        {
            canvas.Text(SourcesEnd, text, PowerFormat.NameOf(trip), Reading, Style.Warning, TextAlign.Right);
            return;
        }
        canvas.Text(CellsBar + CellsBarWidth + 8, text, $"{charge * 100:F0}%", Reading, Style.Text);
        if (lasts > 0)
        {
            PowerFormat.Time(canvas, SourcesEnd, text, lasts, Reading, TextAlign.Right);
        }
    }

    // The most its banks give, and under it how long they last.
    private static void Bus(DisplayCanvas canvas, in ShipInstruments ship, int bus, string name, float x)
    {
        float y = RowAt(5) + 2;
        canvas.Text(x, y + 3, name, Label, Style.Text);
        if (PowerFormat.IsLive(in ship, bus))
        {
            canvas.Text(x + 68, y, $"{PowerFormat.Read(in ship, PowerNames.BusLimit[bus]) / 1e9:F0} GW", Reading, Style.Good);
            y += 25;
        }
        PowerFormat.Lasts(canvas, x + 68, y, in ship, bus, Reading, TextAlign.Left);
    }

    // On a bus without power they do not run, and are orange.
    private static void Avionics(DisplayCanvas canvas, in ShipInstruments ship, float y, Knob knob)
    {
        bool runs = false;
        for (int bus = 0; bus < PowerNames.Buses; ++bus)
        {
            runs |= PowerNames.IsOnBus(knob, bus) && PowerFormat.IsLive(in ship, bus);
        }
        canvas.Text(Names, y + (ButtonHeight - Label) / 2, knob.Label, Label, Style.Text);
        Buttons(canvas, s_load, y, knob, runs ? Style.Good : Style.Warning);
    }

    // A box for each bus, for a load that can be on both. It is green while banks feed
    // that bus and the load has all it needs.
    private static void Boxes(DisplayCanvas canvas, in ShipInstruments ship, float y, Knob knob, bool fine)
    {
        int now = 0;
        for (int bus = 0; bus < PowerNames.Buses; ++bus)
        {
            now |= PowerNames.IsOnBus(knob, bus) ? 1 << bus : 0;
        }
        for (int bus = 0; bus < PowerNames.Buses; ++bus)
        {
            (float x, float width) = s_load[1 + bus];
            KnobButton.Check(canvas, x, y, width, ButtonHeight, Edge, ButtonText, knob, PowerNames.Connector[now ^ (1 << bus)], PowerNames.Selector[1 + bus],
                (now & (1 << bus)) != 0, fine && PowerFormat.IsLive(in ship, bus) ? Style.Good : Style.Warning);
        }
    }

    // Green once it can be lit. Under its name, what its buses give of what that takes, or
    // what the tap gives back.
    private static void Torch(DisplayCanvas canvas, in ShipInstruments ship, float y)
    {
        if (ship.Knob(TorchNames.Breaker) is not { } knob)
        {
            return;
        }
        double start = PowerFormat.Read(in ship, TorchNames.StartPower);
        double limit = PowerFormat.Read(in ship, TorchNames.PowerPort.Feed);
        bool fine = limit >= start || PowerFormat.Read(in ship, TorchNames.Lit) > 0;
        canvas.Text(Names, y + 4, knob.Label, Label, Style.Text);
        Boxes(canvas, in ship, y, knob, fine);
        double tap = PowerFormat.Read(in ship, TorchNames.PowerPort.Gives);
        if (tap > 0)
        {
            canvas.Text(Names, y + 28, $"TAP {tap / 1e6:F0} MW", Label, Style.Good);
        }
        else
        {
            canvas.Text(Names, y + 28, $"{limit / 1e9:F0} OF {start / 1e9:F1} GW", Label, fine ? Style.Good : knob.IsOn ? Style.Warning : Style.Dim);
        }
    }

    // A drive that is still to come, in the place it will have.
    private static void Absent(DisplayCanvas canvas, float y, string name)
    {
        canvas.Text(Names, y + 4, name, Label, Style.Absent);
        canvas.Text(Names, y + 28, "WIP", Label, Style.Absent);
        for (int i = 1; i < s_load.Length; ++i)
        {
            KnobButton.Blank(canvas, s_load[i].X, y, s_load[i].Width, ButtonHeight, Edge, ButtonText, PowerNames.Selector[i]);
        }
    }

    private static void Totals(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Line(Left, Foot - 6, canvas.Width - Left, Foot - 6, 2, Style.Dim);
        canvas.Text(Left, Foot + 6, "SPARE", Label, Style.Dim);
        canvas.Text(Left, Foot + 32, $"{PowerFormat.Read(in ship, PowerNames.Usable) / 1e9:F1} GJ", 34, Style.Text);
        canvas.Text(SecondBus, Foot + 6, "DRAW", Label, Style.Dim);
        canvas.Text(SecondBus, Foot + 32, PowerFormat.Watts(PowerFormat.NetDraw(in ship)), 34, Style.Text);

        // It springs back, so only the one position is worth a button. Orange
        // while there is something to clear.
        if (ship.Knob(PowerNames.Reset) is { } reset)
        {
            bool tripped = PowerFormat.Read(in ship, PowerNames.CellsTrip) > 0;
            foreach (string gauge in PowerNames.BankTrip)
            {
                tripped |= PowerFormat.Read(in ship, gauge) > 0;
            }
            KnobButton.Draw(canvas, LoadFoot, Foot + 8, LoadFootWidth, 60, Edge, 28, reset, 1, Style.Warning);
            if (tripped)
            {
                canvas.Outline(LoadFoot, Foot + 8, LoadFootWidth, 60, 6, Style.Warning);
            }
        }
    }
}
