using Encke.Base.Power;

namespace Encke.Base.Pages;

/// <summary>
/// The panel a ship with power is started from: a drawing of how it flows, from the
/// cells and the banks on the left, through the buses, to the avionics on the right.
/// Each line lights once it carries something. For a large control panel, 0.28 by
/// 0.2 m.
/// </summary>
internal sealed class PowerPanelPage : IDisplayPage
{
    // A finger wants 2 cm, which is 51 units on a panel 0.2 m high.
    private const float ButtonWidth = 60;
    private const float ButtonHeight = 54;
    private const float Step = 68;
    private const float ButtonText = 24;
    private const float Edge = 3;
    private const float Label = 22;
    private const float Reading = 26;
    private const float Line = 5;

    private const float Left = 14;
    private const float BankButtons = 176;
    private const float Rail = 392;
    private const float BusButtons = 412;
    private const float LoadButtons = 574;

    // A side has two banks, one over the other, and the cells and the tie lie
    // between the sides.
    private const float SideA = 38;
    private const float Middle = 190;
    private const float SideB = 268;
    private const float BankRow = 74;
    private const float Foot = 430;

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        canvas.Text(Left, 8, "BANK", Label, Style.Dim);
        canvas.Text(BusButtons, 8, "BUS", Label, Style.Dim);
        canvas.Text(LoadButtons, 8, "AVIONICS", Label, Style.Dim);

        Cells(canvas, in ship);
        Side(canvas, in ship, 0, SideA);
        Side(canvas, in ship, 1, SideB);
        Totals(canvas, in ship);
    }

    private static void Buttons(DisplayCanvas canvas, float x, float y, Knob? knob, Colour second, Colour last)
    {
        // The game stops a ship with power that lacks one; another mod's may show
        // this page on a ship with neither.
        for (int i = 0; knob is not null && i < knob.Positions.Count; ++i)
        {
            Colour lit = i == 0 ? KnobButton.Off : i == knob.Positions.Count - 1 ? last : second;
            KnobButton.Draw(canvas, x + i * Step, y, ButtonWidth, ButtonHeight, Edge, ButtonText, knob, i, lit);
        }
    }

    private static void Cells(DisplayCanvas canvas, in ShipInstruments ship)
    {
        double charge = PowerFormat.Read(in ship, PowerNames.CellsCharge);
        bool on = ship.Knob(PowerNames.Battery) is { IsOn: true };
        Colour line = on ? Style.Warning : Style.Dim;

        // Under the lines, which reach both sides' rails.
        canvas.Line(BankButtons - 8, Middle + 30, Rail, Middle + 30, Line, line);
        canvas.Text(Left, Middle + 2, "CELLS", Label, Style.Dim);
        canvas.Text(BankButtons - 16, Middle, $"{charge * 100:F0}%", Reading, Style.Text, TextAlign.Right);
        canvas.Rectangle(Left, Middle + 32, (BankButtons - 16 - Left) * (float)charge, 14, line);
        canvas.Outline(Left, Middle + 32, BankButtons - 16 - Left, 14, 2, Style.Dim);

        Knob? tie = ship.Knob(PowerNames.Tie);
        bool shut = tie is { IsOn: true };
        var live = (Supply)Math.Max(PowerFormat.Read(in ship, PowerNames.BusSupply[0]), PowerFormat.Read(in ship, PowerNames.BusSupply[1]));
        Buttons(canvas, BusButtons, Middle + 3, tie, default, PowerFormat.ColourOf(shut && live != Supply.None ? live : Supply.Banks));
        canvas.Text(BusButtons + 2 * Step + 4, Middle + 18, "TIE", Label, Style.Dim);
    }

    // The banks of a side, its bus and its avionics, from `top` down.
    private static void Side(DisplayCanvas canvas, in ShipInstruments ship, int bus, float top)
    {
        var supply = (Supply)PowerFormat.Read(in ship, PowerNames.BusSupply[bus]);
        var trip = (Trip)PowerFormat.Read(in ship, PowerNames.BusTrip[bus]);
        bool cells = ship.Knob(PowerNames.Battery) is { IsOn: true };

        // The rail that the side's banks and the cells feed.
        bool banked = false;
        for (int i = bus; i < PowerNames.Banks; i += PowerNames.Buses)
        {
            banked |= ship.Knob(PowerNames.Bank[i]) is { Position: "ON" };
        }
        Colour rail = PowerFormat.ColourOf(banked ? Supply.Banks : cells ? Supply.Cells : Supply.None);
        float first = top + ButtonHeight / 2;
        float middle = first + BankRow / 2;
        canvas.Line(Rail, bus == 0 ? first : Middle + 30, Rail, bus == 0 ? Middle + 30 : first + BankRow, Line, rail);
        canvas.Line(Rail, middle, BusButtons, middle, Line, rail);

        for (int row = 0, i = bus; i < PowerNames.Banks; ++row, i += PowerNames.Buses)
        {
            Bank(canvas, in ship, i, top + row * BankRow);
        }

        Knob? feed = ship.Knob(PowerNames.Bus[bus]);
        Knob? avionics = ship.Knob(PowerNames.Avionics[bus]);
        float buttons = middle - ButtonHeight / 2;
        Colour live = PowerFormat.ColourOf(supply);
        canvas.Line(BusButtons + 2 * Step - 8, middle, LoadButtons, middle, Line, live);
        canvas.Text(BusButtons, buttons - Label - 4, bus == 0 ? "A" : "B", Label, Style.Text);
        if (trip != Trip.None)
        {
            canvas.Text(BusButtons, buttons + ButtonHeight + 6, PowerFormat.NameOf(trip), Label, Style.Warning);
        }
        else
        {
            canvas.Text(BusButtons, buttons + ButtonHeight + 6, PowerFormat.NameOf(supply), Label, live);
        }
        Buttons(canvas, BusButtons, buttons, feed, default, supply == Supply.Cells ? Style.Warning : Style.Good);

        canvas.Text(LoadButtons, buttons - Label - 4, bus == 0 ? "A" : "B", Label, Style.Text);
        // On without power is not running.
        Buttons(canvas, LoadButtons, buttons, avionics, default, supply == Supply.None ? Style.Warning : Style.Good);
    }

    private static void Bank(DisplayCanvas canvas, in ShipInstruments ship, int bank, float y)
    {
        Knob? knob = ship.Knob(PowerNames.Bank[bank]);
        double charge = PowerFormat.Read(in ship, PowerNames.BankCharge[bank]);
        double leads = PowerFormat.Read(in ship, PowerNames.BankLeads[bank]);
        bool ready = PowerFormat.Read(in ship, PowerNames.BankReady[bank]) > 0;
        var trip = (Trip)PowerFormat.Read(in ship, PowerNames.BankTrip[bank]);

        canvas.Text(Left, y + 8, $"{bank + 1}", 38, Style.Text);
        canvas.Text(Left + 30, y, $"{charge / 1e9:F2} GJ", Reading, Style.Text);
        if (trip != Trip.None)
        {
            canvas.Text(Left + 30, y + 28, PowerFormat.NameOf(trip), Label, Style.Warning);
        }
        else
        {
            canvas.Text(Left + 30, y + 28, $"{leads:F0} K", Reading, ready ? Style.Good : Style.Dim);
        }
        canvas.Line(BankButtons + 3 * Step - 8, y + ButtonHeight / 2, Rail, y + ButtonHeight / 2, Line,
            PowerFormat.ColourOf(knob is { Position: "ON" } ? Supply.Banks : Supply.None));
        // PRE goes from orange to green as the leads get cold: ON may follow.
        Buttons(canvas, BankButtons, y, knob, ready ? Style.Good : Style.Warning, Style.Good);
    }

    private static void Totals(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Line(Left, Foot - 10, canvas.Width - Left, Foot - 10, 2, Style.Dim);
        canvas.Text(Left, Foot, "USABLE", Label, Style.Dim);
        canvas.Text(Left, Foot + 28, $"{PowerFormat.Read(in ship, PowerNames.Usable) / 1e9:F1} GJ", 34, Style.Text);
        canvas.Text(200, Foot, "DRAW", Label, Style.Dim);
        canvas.Text(200, Foot + 28, $"{PowerFormat.Read(in ship, PowerNames.Draw) / 1000:F0} kW", 34, Style.Text);
        canvas.Text(380, Foot, "LASTS", Label, Style.Dim);
        PowerFormat.Time(canvas, 380, Foot + 28, PowerFormat.Read(in ship, PowerNames.Lasts), 34, TextAlign.Left);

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
            float x = LoadButtons;
            KnobButton.Draw(canvas, x, Foot + 4, 2 * Step - 8, ButtonHeight + 8, tripped ? 6 : Edge, 28, reset, 1, Style.Warning);
            if (tripped)
            {
                canvas.Outline(x, Foot + 4, 2 * Step - 8, ButtonHeight + 8, 6, Style.Warning);
            }
        }
    }
}
