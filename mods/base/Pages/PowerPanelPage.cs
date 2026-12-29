using Encke.Base.Drive;
using Encke.Base.Power;

namespace Encke.Base.Pages;

/// <summary>
/// The panel a ship with power is started from: a drawing of how it flows, from the
/// cells and the banks on the left, through the buses, to what each feeds on the
/// right. Each line lights once it carries something. For a large control panel, 0.28
/// by 0.2 m, with tabs.
/// </summary>
internal sealed class PowerPanelPage : IDisplayPage
{
    // A finger wants 2 cm, which is 51 units on a panel 0.2 m high.
    private const float ButtonWidth = 60;
    private const float ButtonHeight = 52;
    private const float Step = 68;
    private const float ButtonText = 24;
    private const float Edge = 3;
    private const float Label = 20;
    private const float Reading = 25;
    private const float Line = 5;

    // The columns: a bank's readings and its buttons, the rail they feed, the bus,
    // the rail that it feeds, and the loads on that.
    private const float Left = 14;
    private const float BankButtons = 176;
    private const float SourceRail = 392;
    private const float BusButtons = 412;
    private const float LoadRail = 552;
    private const float LoadButtons = 566;
    private const float LoadWidth = 138;

    // A side has two rows, for its banks and for its loads, and the cells and the
    // tie lie between the sides.
    private const float SideA = 32;
    private const float SideB = 238;
    private const float Row = 64;
    private const float Middle = 169;
    private const float Foot = 372;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        canvas.Text(Left, 6, "BANK", Label, Style.Dim);
        canvas.Text(BusButtons, 6, "BUS", Label, Style.Dim);
        canvas.Text(LoadButtons, 6, "FEEDS", Label, Style.Dim);

        Cells(canvas, in ship);
        Side(canvas, in ship, 0, SideA);
        Side(canvas, in ship, 1, SideB);
        Tie(canvas, in ship);

        // The game stops a ship with power that lacks a knob; another mod's may
        // show this page on a ship with none.
        if (ship.Knob(PowerNames.Avionics[0]) is { } avionicsA)
        {
            Load(canvas, SideA, avionicsA, SupplyOf(in ship, 0));
        }
        if (ship.Knob(PowerNames.Avionics[1]) is { } avionicsB)
        {
            Load(canvas, SideB, avionicsB, SupplyOf(in ship, 1));
        }
        if (ship.Knob(CandleNames.Breaker) is { } candles)
        {
            // They ask more than the cells ever give.
            Supply supply = SupplyOf(in ship, 1);
            Load(canvas, SideB + Row, candles, supply == Supply.Banks ? supply : Supply.None);
        }
        TorchLoad(canvas, in ship, SideA + Row);
        Totals(canvas, in ship);
    }

    private static Supply SupplyOf(in ShipInstruments ship, int bus) => (Supply)PowerFormat.Read(in ship, PowerNames.BusSupply[bus]);

    private static void Buttons(DisplayCanvas canvas, float x, float y, Knob? knob, Colour between, Colour last)
    {
        for (int i = 0; knob is not null && i < knob.Positions.Count; ++i)
        {
            Colour lit = i == 0 ? KnobButton.Off : i == knob.Positions.Count - 1 ? last : between;
            KnobButton.Draw(canvas, x + i * Step, y, ButtonWidth, ButtonHeight, Edge, ButtonText, knob, i, lit);
        }
    }

    private static void Cells(DisplayCanvas canvas, in ShipInstruments ship)
    {
        double charge = PowerFormat.Read(in ship, PowerNames.CellsCharge);
        Colour line = ship.Knob(PowerNames.Battery) is { IsOn: true } ? Style.Warning : Style.Dim;
        float middle = Middle + ButtonHeight / 2;

        // Under the lines, which reach both sides' rails.
        canvas.Line(BankButtons - 8, middle, SourceRail, middle, Line, line);
        canvas.Text(Left, Middle + 4, "CELLS", Label, Style.Dim);
        canvas.Text(BankButtons - 16, Middle, $"{charge * 100:F0}%", Reading, Style.Text, TextAlign.Right);
        canvas.Rectangle(Left, middle + 4, (BankButtons - 16 - Left) * (float)charge, 14, line);
        canvas.Outline(Left, middle + 4, BankButtons - 16 - Left, 14, 2, Style.Dim);
    }

    // It joins what the buses feed, and so breaks the rail there while open.
    private static void Tie(DisplayCanvas canvas, in ShipInstruments ship)
    {
        Knob? tie = ship.Knob(PowerNames.Tie);
        bool shut = tie is { IsOn: true };
        var live = (Supply)Math.Max((int)SupplyOf(in ship, 0), (int)SupplyOf(in ship, 1));
        float top = SideA + Row + ButtonHeight / 2;
        float bottom = SideB + ButtonHeight / 2;
        float middle = Middle + ButtonHeight / 2;
        if (shut)
        {
            canvas.Line(LoadRail, top, LoadRail, bottom, Line, PowerFormat.ColourOf(live));
        }
        else
        {
            canvas.Line(LoadRail, top, LoadRail, middle - 14, Line, PowerFormat.ColourOf(SupplyOf(in ship, 0)));
            canvas.Line(LoadRail, middle + 14, LoadRail, bottom, Line, PowerFormat.ColourOf(SupplyOf(in ship, 1)));
        }
        Buttons(canvas, BusButtons, Middle, tie, default, live == Supply.None ? Style.Warning : PowerFormat.ColourOf(live));
        canvas.Text(LoadButtons, middle - Label / 2, "TIE", Label, Style.Dim);
    }

    // The banks of a side and its bus, from `top` down, and the rail that it feeds.
    private static void Side(DisplayCanvas canvas, in ShipInstruments ship, int bus, float top)
    {
        Supply supply = SupplyOf(in ship, bus);
        var trip = (Trip)PowerFormat.Read(in ship, PowerNames.BusTrip[bus]);
        bool cells = ship.Knob(PowerNames.Battery) is { IsOn: true };

        // What the side's banks and the cells feed.
        bool banked = false;
        for (int i = bus; i < PowerNames.Banks; i += PowerNames.Buses)
        {
            banked |= ship.Knob(PowerNames.Bank[i]) is { Position: "ON" };
        }
        Colour source = PowerFormat.ColourOf(banked ? Supply.Banks : cells ? Supply.Cells : Supply.None);
        float first = top + ButtonHeight / 2;
        float middle = first + Row / 2;
        float between = Middle + ButtonHeight / 2;
        canvas.Line(SourceRail, bus == 0 ? first : between, SourceRail, bus == 0 ? between : first + Row, Line, source);
        canvas.Line(SourceRail, middle, BusButtons, middle, Line, source);
        for (int row = 0, i = bus; i < PowerNames.Banks; ++row, i += PowerNames.Buses)
        {
            Bank(canvas, in ship, i, top + row * Row);
        }

        Colour live = PowerFormat.ColourOf(supply);
        float buttons = middle - ButtonHeight / 2;
        canvas.Line(BusButtons + 2 * Step - 8, middle, LoadRail, middle, Line, live);
        canvas.Line(LoadRail, first, LoadRail, first + Row, Line, live);
        canvas.Text(BusButtons, buttons - Label - 4, bus == 0 ? "A" : "B", Label, Style.Text);
        Buttons(canvas, BusButtons, buttons, ship.Knob(PowerNames.Bus[bus]), default, supply == Supply.Cells ? Style.Warning : Style.Good);

        // What feeds it, and the most that gives.
        float under = buttons + ButtonHeight + 5;
        double limit = PowerFormat.Read(in ship, PowerNames.BusLimit[bus]);
        if (trip != Trip.None)
        {
            canvas.Text(BusButtons, under, PowerFormat.NameOf(trip), Label, Style.Warning);
        }
        else if (supply == Supply.Banks)
        {
            canvas.Text(BusButtons, under, $"BANKS {limit / 1e9:F0} GW", Label, live);
        }
        else
        {
            canvas.Text(BusButtons, under, PowerFormat.NameOf(supply), Label, live);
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
        canvas.Text(Left + 30, y, $"{charge / 1e9:F2} GJ", Reading, Style.Text);
        if (trip != Trip.None)
        {
            canvas.Text(Left + 30, y + 28, PowerFormat.NameOf(trip), Label, Style.Warning);
        }
        else
        {
            canvas.Text(Left + 30, y + 27, $"{leads:F0} K", Reading, ready ? Style.Good : Style.Dim);
        }
        canvas.Line(BankButtons + 3 * Step - 8, y + ButtonHeight / 2, SourceRail, y + ButtonHeight / 2, Line,
            PowerFormat.ColourOf(knob is { Position: "ON" } ? Supply.Banks : Supply.None));
        // PRE goes from orange to green as the leads get cold: ON may follow.
        Buttons(canvas, BankButtons, y, knob, ready ? Style.Good : Style.Warning, Style.Good);
    }

    // On without power is not running, and orange.
    private static void Load(DisplayCanvas canvas, float y, Knob knob, Supply supply)
    {
        canvas.Line(LoadRail, y + ButtonHeight / 2, LoadButtons, y + ButtonHeight / 2, Line, PowerFormat.ColourOf(supply));
        KnobButton.Toggle(canvas, LoadButtons, y, LoadWidth, ButtonHeight, Edge, 21, knob, supply == Supply.None ? Style.Warning : Style.Good);
    }

    // Green once it can be lit. Under it, what the bus gives of what that takes, or
    // what the tap gives back.
    private static void TorchLoad(DisplayCanvas canvas, in ShipInstruments ship, float y)
    {
        if (ship.Knob(TorchNames.Breaker) is not { } knob)
        {
            return;
        }
        double start = PowerFormat.Read(in ship, TorchNames.StartPower);
        double limit = PowerFormat.Read(in ship, PowerNames.BusLimit[0]);
        bool fine = limit >= start || PowerFormat.Read(in ship, TorchNames.Lit) > 0;
        canvas.Line(LoadRail, y + ButtonHeight / 2, LoadButtons, y + ButtonHeight / 2, Line, PowerFormat.ColourOf(SupplyOf(in ship, 0)));
        KnobButton.Toggle(canvas, LoadButtons, y, LoadWidth, ButtonHeight, Edge, 21, knob, fine ? Style.Good : Style.Warning);
        double tap = PowerFormat.Read(in ship, TorchNames.PowerPort.Gives);
        if (tap > 0)
        {
            canvas.Text(LoadButtons, y + ButtonHeight + 5, $"TAP {tap / 1e6:F0} MW", Label, Style.Good);
        }
        else
        {
            canvas.Text(LoadButtons, y + ButtonHeight + 5, $"{limit / 1e9:F0} OF {start / 1e9:F1} GW", Label, fine ? Style.Good : knob.IsOn ? Style.Warning : Style.Dim);
        }
    }

    private static void Totals(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Line(Left, Foot - 6, canvas.Width - Left, Foot - 6, 2, Style.Dim);
        canvas.Text(Left, Foot + 6, "USABLE", Label, Style.Dim);
        canvas.Text(Left, Foot + 32, $"{PowerFormat.Read(in ship, PowerNames.Usable) / 1e9:F1} GJ", 34, Style.Text);
        canvas.Text(200, Foot + 6, "DRAW", Label, Style.Dim);
        canvas.Text(200, Foot + 32, PowerFormat.Watts(PowerFormat.Read(in ship, PowerNames.Draw)), 34, Style.Text);
        canvas.Text(380, Foot + 6, "LASTS", Label, Style.Dim);
        PowerFormat.Lasts(canvas, 380, Foot + 32, in ship, 34, TextAlign.Left);

        // It springs back, so only the one position is worth a button. Orange
        // while there is something to clear.
        if (ship.Knob(PowerNames.Reset) is { } reset)
        {
            bool tripped = false;
            foreach (string gauge in PowerNames.BankTrip)
            {
                tripped |= PowerFormat.Read(in ship, gauge) > 0;
            }
            foreach (string gauge in PowerNames.BusTrip)
            {
                tripped |= PowerFormat.Read(in ship, gauge) > 0;
            }
            KnobButton.Draw(canvas, LoadButtons, Foot + 8, LoadWidth, 60, Edge, 28, reset, 1, Style.Warning);
            if (tripped)
            {
                canvas.Outline(LoadButtons, Foot + 8, LoadWidth, 60, 6, Style.Warning);
            }
        }
    }
}
