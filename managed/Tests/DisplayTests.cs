using Encke.ModHost;
using Encke.Wire;

namespace Encke.Tests;

public unsafe class DisplayTests
{
    private static readonly Colour s_white = new(255, 255, 255);

    private sealed class Page(Action<DisplayCanvas>? draw = null) : IDisplayPage
    {
        public void Draw(DisplayCanvas canvas, in ShipInstruments ship) => draw?.Invoke(canvas);
    }

    private static readonly ShipId s_ship = new(1);

    // A ship with two displays, the first starting with `left`.
    private static (DisplayBoard Board, CommandQueue Commands) Ship(string? left = null)
    {
        (DisplayBoard board, CommandQueue commands, _) = Ship(
            [new ShipDisplayPlan("left", 0, "seat_left", 1, 1, left), new ShipDisplayPlan("centre", 0, "seat_centre", 1, 1)], []);
        return (board, commands);
    }

    private static (DisplayBoard Board, CommandQueue Commands, ShipKnobs Knobs) Ship(ShipDisplayPlan[] displays, KnobPlan[] plans)
    {
        var knobs = new ShipKnobs();
        knobs.Add(s_ship, plans);
        var ships = new ShipDisplays();
        ships.Add(s_ship, displays, [], knobs, new ShipGauges());
        var commands = new CommandQueue();
        ships.Listen(commands);
        knobs.Listen(commands);
        commands.Seal();
        DisplayState[] states = [.. ships.Of(s_ship).ToArray().Select(d => new DisplayState(d.Name, 512, 512, d))];
        return (new DisplayBoard(states, s_ship, ships, commands), commands, knobs);
    }

    private static DisplayBoard Board() => Ship().Board;

    // Draws a display as a frame would.
    private static void Draw(DisplayBoard board, int display)
    {
        DisplayState state = board.Displays[display];
        state.Canvas.Begin();
        board.Showing(state)?.Page.Draw(state.Canvas, default);
        board.Finish(state);
    }

    private static string? Showing(DisplayBoard board, int display) => board.Showing(board.Displays[display])?.FullName;

    private static DisplayCanvas Canvas()
    {
        var canvas = new DisplayCanvas(512, 512);
        canvas.Begin();
        return canvas;
    }

    private static DrawCommand[] Commands(DisplayCanvas canvas)
    {
        DisplayFrame frame = default;
        canvas.Finish(&frame);
        return new ReadOnlySpan<DrawCommand>(frame.Commands, frame.CommandCount).ToArray();
    }

    [Fact]
    public void PagesStepRoundInTheOrderTheyCame()
    {
        (DisplayBoard board, CommandQueue commands) = Ship("base:drive");
        var first = new Displays("base", board);
        var second = new Displays("other", board);
        first.Register("flight", new Page());
        first.Register("drive", new Page());
        second.Register("flight", new Page());
        board.Seal();

        Assert.Equal("base:drive", Showing(board, 0));
        Assert.Null(Showing(board, 1));

        // Nothing changes until the simulation hears of it.
        Assert.True(first.ShowNext(s_ship, "left"));
        Assert.Equal("base:drive", Showing(board, 0));
        commands.Deliver();
        Assert.Equal("other:flight", Showing(board, 0));

        // Two before one step count as two.
        first.ShowNext(s_ship, "left");
        first.ShowNext(s_ship, "left");
        commands.Deliver();
        Assert.Equal("base:drive", Showing(board, 0));
        first.ShowNext(s_ship, "left", 4);
        commands.Deliver();
        Assert.Equal("other:flight", Showing(board, 0));

        // From blank, the first page there is.
        first.ShowNext(s_ship, "centre");
        first.ShowNext(s_ship, "centre", 0);
        commands.Deliver();
        Assert.Equal("base:flight", Showing(board, 1));
        Assert.Equal("other:flight", Showing(board, 0));

        Assert.False(first.ShowNext(s_ship, "right"));
        Assert.False(first.ShowNext(new ShipId(2), "left"));
    }

    [Fact]
    public void ATabShowsItsPage()
    {
        (DisplayBoard board, CommandQueue commands) = Ship("base:a");
        var displays = new Displays("base", board);
        displays.Register("a", new Page());
        displays.RegisterPanel("switches", new Page());
        displays.Register("b", new Page());
        Draw(board, 0);

        // Two tabs, half of the width each: the panels' page has none.
        board.Point(0, 400, 459, press: true);
        commands.Deliver();
        Assert.Equal("base:a", Showing(board, 0));
        board.Point(0, 400, 490, press: false);
        commands.Deliver();
        Assert.Equal("base:a", Showing(board, 0));
        board.Point(0, 400, 490, press: true);
        commands.Deliver();
        Assert.Equal("base:b", Showing(board, 0));
        Assert.Null(Showing(board, 1));
        Assert.False(board.Show(s_ship, "left", "base:switches"));
    }

    [Fact]
    public void ManyPagesShareTheTabsThereIsRoomFor()
    {
        (DisplayBoard board, CommandQueue commands) = Ship("base:p0");
        var displays = new Displays("base", board);
        for (int i = 0; i < 9; ++i)
        {
            displays.Register($"p{i}", new Page());
        }

        // Five fit: one back, three pages about the one shown, one on.
        void Press(float x)
        {
            Draw(board, 0);
            board.Point(0, x, 490, press: true);
            commands.Deliver();
        }
        Press(500);
        Assert.Equal("base:p1", Showing(board, 0));
        Press(10);
        Press(10);
        Assert.Equal("base:p8", Showing(board, 0));
        Press(500);
        Assert.Equal("base:p0", Showing(board, 0));
        Press(350);
        Assert.Equal("base:p2", Showing(board, 0));
    }

    [Fact]
    public void APanelTurnsKnobsAndTheyLightDisplays()
    {
        (DisplayBoard board, CommandQueue commands, ShipKnobs knobs) = Ship(
            [
                new ShipDisplayPlan("screen", 0, "s", 1, 1, "base:a", null, ["battery", "power"]),
                new ShipDisplayPlan("panel", 0, "p", 1, 1, "base:switches", ["power"]),
            ],
            [new KnobPlan("battery", "BATTERY", ["OFF", "ON"], "ON"), new KnobPlan("power", "POWER", ["OFF", "ON"], "OFF")]);
        var displays = new Displays("base", board);
        displays.Register("a", new Page());
        displays.Register("b", new Page());
        displays.RegisterPanel("switches", new Page(canvas =>
        {
            Knob knob = Assert.Single(canvas.Knobs);
            canvas.Touch(0, 0, 512, 512, knob, "OFF");
            canvas.Touch(100, 100, 100, 100, knob, "ON");
            Assert.Throws<ArgumentException>(() => canvas.Touch(0, 0, 1, 1, knob, "HALF"));
        }));
        board.CheckPages();
        Assert.False(board.Displays[0].Lit);
        Assert.True(board.Displays[1].Lit);
        Assert.Equal((460f, 512f), (board.Displays[0].Canvas.Height, board.Displays[1].Canvas.Height));

        // Dark, it takes neither a key nor a finger.
        Draw(board, 0);
        board.ShowNext(s_ship, "screen", 1);
        board.Point(0, 400, 490, press: true);
        commands.Deliver();
        Assert.Equal("base:a", Showing(board, 0));

        // The later of two that overlap, at the next step.
        Draw(board, 1);
        board.Point(1, 150, 150, press: true);
        Assert.False(board.Displays[0].Lit);
        commands.Deliver();
        Assert.True(board.Displays[0].Lit);
        Assert.Equal("ON", knobs.Find(s_ship, "power")!.Position);
        board.Point(1, 50, 50, press: true);
        commands.Deliver();
        Assert.False(board.Displays[0].Lit);

        CommandSender<TurnKnob> sender = ShipKnobs.Sender(commands);
        sender.Send(new TurnKnob(s_ship, 2, 1));
        sender.Send(new TurnKnob(s_ship, 1, 2));
        sender.Send(new TurnKnob(s_ship, -1, -1));
        sender.Send(new TurnKnob(new ShipId(9), 1, 1));
        commands.Deliver();
        Assert.False(knobs.Find(s_ship, "power")!.IsOn);
    }

    [Fact]
    public void APanelHasTabsForItsOwnPagesAlone()
    {
        (DisplayBoard board, CommandQueue commands, _) = Ship(
            [
                new ShipDisplayPlan("panel", 0, "p", 1, 1, "base:power", [], null, ["base:power", "other:pumps"]),
                new ShipDisplayPlan("bare", 0, "b", 1, 1, "base:power", []),
            ],
            []);
        var displays = new Displays("base", board);
        displays.Register("flight", new Page());
        displays.RegisterPanel("switches", new Page());
        displays.RegisterPanel("power", new Page(), label: "VOLTS");
        new Displays("other", board).RegisterPanel("pumps", new Page());
        board.CheckPages();
        Assert.Equal((460f, 512f), (board.Displays[0].Canvas.Height, board.Displays[1].Canvas.Height));

        // Two tabs of half the width.
        Draw(board, 0);
        DisplayFrame frame = default;
        board.Displays[0].Canvas.Finish(&frame);
        Assert.Equal("VOLTSPUMPS", System.Text.Encoding.UTF8.GetString(frame.Text, frame.TextLength));
        board.Point(0, 400, 490, press: true);
        commands.Deliver();
        Assert.Equal("other:pumps", Showing(board, 0));

        // No others, by name either, and keys do not step it.
        Assert.False(board.Show(s_ship, "panel", "base:switches"));
        Assert.True(board.Show(s_ship, "bare", "base:switches"));
        Assert.True(board.Show(s_ship, "panel", "base:power"));
        board.ShowNext(s_ship, "panel", 1);
        commands.Deliver();
        Assert.Equal("base:power", Showing(board, 0));
    }

    [Fact]
    public void APanelsTabIsAPageThatSomeModHas()
    {
        DisplayBoard board = Ship([new ShipDisplayPlan("panel", 0, "p", 1, 1, "base:a", [], null, ["base:a", "base:gone", "base:b"])], []).Board;
        var displays = new Displays("base", board);
        displays.RegisterPanel("a", new Page());
        displays.Register("b", new Page());
        string message = Assert.Throws<InvalidDataException>(board.CheckPages).Message;
        Assert.Contains("the display panel of ship 1 has a tab for \"base:gone\"", message);
        Assert.Contains("has a tab for \"base:b\", which is a page for displays", message);
    }

    [Fact]
    public void TheMarkerIsAsLargeOnASmallPanelAsOnADisplay()
    {
        DisplayBoard board = Ship(
            [new ShipDisplayPlan("screen", 0, "s", 0.2, 0.2), new ShipDisplayPlan("panel", 0, "p", 0.05, 0.05, null, [])], []).Board;
        DrawCommand Marker(int display)
        {
            board.Point(display, 100, 100, press: false);
            Draw(board, display);
            return Commands(board.Displays[display].Canvas)[^1];
        }

        // Radii in the units of each, 512 to its height: 4 times as many of a
        // panel a quarter as high.
        Assert.Equal((DrawKind.Arc, 5f, 4f), (Marker(0).Kind, Marker(0).X1, Marker(0).Size));
        Assert.Equal((DrawKind.Arc, 20f, 8f), (Marker(1).Kind, Marker(1).X1, Marker(1).Size));

        // Over a wider dark one, on the panel alone.
        DrawCommand[] panel = Commands(board.Displays[1].Canvas);
        Assert.Equal([16f, 8f], panel.Select(c => c.Size));
        Assert.Single(Commands(board.Displays[0].Canvas), c => c.Kind == DrawKind.Arc);
    }

    [Fact]
    public void APanelDoesNotStartWithADisplaysPage()
    {
        DisplayBoard board = Ship([new ShipDisplayPlan("panel", 0, "p", 1, 1, "base:a", [])], []).Board;
        new Displays("base", board).Register("a", new Page());
        Assert.Contains("a page for displays, and this is a panel", Assert.Throws<InvalidDataException>(board.CheckPages).Message);
    }

    [Fact]
    public void SteppingWithNoPagesDoesNothing()
    {
        (DisplayBoard board, CommandQueue commands) = Ship();
        Assert.True(board.ShowNext(s_ship, "left", 1));
        commands.Deliver();
        Assert.Null(Showing(board, 0));
    }

    [Fact]
    public void ADisplayMustStartWithAPageThatSomeModHas()
    {
        DisplayBoard wrong = Ship("base:flihgt").Board;
        new Displays("base", wrong).Register("flight", new Page());
        string message = Assert.Throws<InvalidDataException>(wrong.CheckPages).Message;
        Assert.Contains("the display left of ship 1 starts with \"base:flihgt\"", message);
        Assert.Contains("there are base:flight", message);
        Assert.False(wrong.Show(s_ship, "left", "base:flihgt"));

        // A blank one is no mistake.
        DisplayBoard right = Ship("base:flight").Board;
        new Displays("base", right).Register("flight", new Page());
        right.CheckPages();
    }

    [Fact]
    public void ACommandThatMakesNoSenseChangesNothing()
    {
        (DisplayBoard board, CommandQueue commands) = Ship("base:flight");
        new Displays("base", board).Register("flight", new Page());
        CommandSender<ShowPage> sender = ShipDisplays.Sender(commands);
        sender.Send(new ShowPage { Ship = s_ship, Display = 2, Length = 1 });
        sender.Send(new ShowPage { Ship = s_ship, Display = -1, Length = 1 });
        sender.Send(new ShowPage { Ship = s_ship, Display = 0, Length = PageNameBytes.MostBytes + 1 });
        sender.Send(new ShowPage { Ship = new ShipId(9), Display = 0, Length = 1 });
        commands.Deliver();
        Assert.Equal("base:flight", Showing(board, 0));
    }

    [Fact]
    public void MistakesSayWhatThereIs()
    {
        DisplayBoard board = Board();
        var displays = new Displays("base", board);
        displays.Register("flight", new Page());

        Assert.Contains("already", Assert.Throws<ArgumentException>(() => displays.Register("flight", new Page())).Message);
        Assert.Contains("\"Flight\"", Assert.Throws<ArgumentException>(() => displays.Register("Flight", new Page())).Message);
        Assert.Contains("too long", Assert.Throws<ArgumentException>(() => displays.Register(new string('a', 60), new Page())).Message);

        board.Seal();
        Assert.Throws<InvalidOperationException>(() => displays.Register("late", new Page()));
    }

    [Fact]
    public void ABarAboutAMiddleMayReachBackwards()
    {
        DisplayCanvas canvas = Canvas();
        canvas.Rectangle(100, 50, -30, 10, s_white);
        DrawCommand bar = Assert.Single(Commands(canvas));
        Assert.Equal((70f, 50f, 100f, 60f), (bar.X0, bar.Y0, bar.X1, bar.Y1));
    }

    [Fact]
    public void AFillIsAColourOrAGradient()
    {
        var black = new Colour(0, 0, 0);
        DisplayCanvas canvas = Canvas();
        canvas.Rectangle(0, 0, 10, 10, s_white);
        canvas.Rectangle(0, 0, 10, 10, Gradient.Vertical(s_white, black), 4);
        canvas.Rectangle(0, 0, 10, 10, Gradient.Horizontal(s_white, black));
        canvas.Rectangle(0, 0, 10, 10, Gradient.Angled(30, s_white, black));
        canvas.Outline(0, 0, 10, 10, 2, s_white, 4);
        DrawCommand[] drawn = Commands(canvas);

        Assert.Equal(s_white.Packed, drawn[0].ColourTo);
        Assert.Equal(0, drawn[0].Radius);
        Assert.All(drawn[1..4], c => Assert.Equal((s_white.Packed, black.Packed), (c.Colour, c.ColourTo)));
        Assert.Equal([180f, 90f, 30f], drawn[1..4].Select(c => c.From));
        Assert.Equal(4, drawn[1].Radius);
        Assert.Equal((2f, 4f), (drawn[4].Size, drawn[4].Radius));
    }

    [Fact]
    public void AnImageIsAsItWasPaintedUnlessTinted()
    {
        DisplayCanvas canvas = Canvas();
        var image = new DisplayImage(3, 64, 32);
        canvas.Image(10, 20, 64, 32, image);
        canvas.Image(10, 20, 64, 32, image, 5, new Colour(255, 0, 0, 128));
        DrawCommand[] drawn = Commands(canvas);
        Assert.Equal((DrawKind.Image, 3, 0xFFFFFFFFu, 0f), (drawn[0].Kind, drawn[0].Image, drawn[0].Colour, drawn[0].Radius));
        Assert.Equal((10f, 20f, 74f, 52f), (drawn[0].X0, drawn[0].Y0, drawn[0].X1, drawn[0].Y1));
        Assert.Equal((0x800000FFu, 5f), (drawn[1].Colour, drawn[1].Radius));
    }

    private static (float, float, float, float) Corners(DrawCommand c) => (c.X0, c.Y0, c.X1, c.Y1);

    [Fact]
    public void ClipsLieInOneAnotherAndEndWithTheirBraces()
    {
        DisplayCanvas canvas = Canvas();
        using (canvas.Clip(100, 100, 200, 200))
        {
            canvas.Line(0, 0, 1, 1, 1, s_white);
            using (canvas.Clip(250, 50, 200, 100))
            {
                canvas.Line(0, 0, 1, 1, 1, s_white);
            }
            canvas.Line(0, 0, 1, 1, 1, s_white);

            // Nothing in common, and no number at all: nothing shows.
            using (canvas.Clip(400, 400, 10, 10))
            {
                canvas.Line(0, 0, 1, 1, 1, s_white);
            }
            using (canvas.Clip(float.NaN, 0, 10, 10))
            {
                canvas.Line(0, 0, 1, 1, 1, s_white);
            }
        }
        canvas.Line(0, 0, 1, 1, 1, s_white);

        // One for each line, as it holds there: of two in a row only the last stays.
        DrawCommand[] drawn = Commands(canvas);
        Assert.Equal(12, drawn.Length);
        Assert.All(drawn.Where((_, i) => i % 2 == 0), c => Assert.Equal(DrawKind.Clip, c.Kind));
        Assert.Equal((100f, 100f, 300f, 300f), Corners(drawn[0]));
        Assert.Equal((250f, 100f, 300f, 150f), Corners(drawn[2]));
        Assert.Equal((100f, 100f, 300f, 300f), Corners(drawn[4]));
        Assert.Equal((0f, 0f, 0f, 0f), Corners(drawn[6]));
        Assert.Equal((0f, 0f, 0f, 0f), Corners(drawn[8]));
        Assert.True(drawn[10].X1 > 512 && drawn[10].Y1 > 512);
    }

    [Fact]
    public void ClearingInAClipKeepsTheClip()
    {
        DisplayCanvas canvas = Canvas();
        using (canvas.Clip(10, 10, 20, 20))
        {
            canvas.Line(0, 0, 1, 1, 1, s_white);
            canvas.Clear(s_white);
            Assert.Equal((10f, 10f, 30f, 30f), Corners(Assert.Single(Commands(canvas))));
        }
        canvas.Begin();
        Assert.Empty(Commands(canvas));
    }

    [Fact]
    public void WhatIsCutOffCannotBeTouchedAndTheTabsAlwaysCan()
    {
        (DisplayBoard board, CommandQueue commands, ShipKnobs knobs) = Ship(
            [new ShipDisplayPlan("panel", 0, "p", 1, 1, "base:a", ["power"], null, ["base:a", "base:b"])],
            [new KnobPlan("power", "POWER", ["OFF", "ON"], "OFF")]);
        var displays = new Displays("base", board);
        displays.RegisterPanel("a", new Page(canvas =>
        {
            // Never disposed of, which the tabs are not to suffer from.
            canvas.Clip(0, 100, 512, 100);
            canvas.Touch(0, 50, 512, 100, canvas.Knobs[0], "ON");
            Assert.False(canvas.Touch(0, 300, 512, 50, canvas.Knobs[0], "ON"));
        }));
        displays.RegisterPanel("b", new Page());
        board.CheckPages();

        void Press(float x, float y)
        {
            Draw(board, 0);
            board.Point(0, x, y, press: true);
            commands.Deliver();
        }
        Press(10, 75);
        Press(10, 320);
        Assert.Equal("OFF", knobs.Find(s_ship, "power")!.Position);
        Press(10, 125);
        Assert.Equal("ON", knobs.Find(s_ship, "power")!.Position);
        Press(400, 490);
        Assert.Equal("base:b", Showing(board, 0));
    }

    [Theory]
    [InlineData("89504E470D0A1A0A0000000D494844520000020000000100", 512, 256)]
    // A JPG whose APP0 segment, of 4 bytes, comes before its frame.
    [InlineData("FFD8FFE000040102FFC0001108010002000301", 512, 256)]
    // A progressive one's, after a Huffman table, FFC4, which is no frame.
    [InlineData("FFD8FFC400040102FFC2001108010002000301", 512, 256)]
    // Cut short.
    [InlineData("FFD8FFC400040102", 0, 0)]
    [InlineData("89504E470D0A1A0A", 0, 0)]
    [InlineData("474946383961", 0, 0)]
    [InlineData("", 0, 0)]
    public void AnImagesSizeIsInItsFirstBytes(string bytes, int width, int height)
    {
        string path = Path.GetTempFileName();
        try
        {
            File.WriteAllBytes(path, Convert.FromHexString(bytes));
            Assert.Equal(width == 0 ? null : (width, height), DisplayImage.SizeOf(path));
        }
        finally
        {
            File.Delete(path);
        }
    }

    [Fact]
    public void ImagesAreLoadedAsTheGameBegins()
    {
        DisplayBoard board = Board();
        board.Seal();
        Assert.Throws<InvalidOperationException>(() => new Displays("base", board).LoadImage("images/a.png"));
    }

    [Fact]
    public void TextsLieOneAfterAnotherHoweverMany()
    {
        DisplayCanvas canvas = Canvas();
        for (int i = 0; i < 1000; ++i)
        {
            canvas.Text(0, 0, $"n{i} \u00e9", 20, s_white);
        }
        DisplayFrame frame = default;
        canvas.Finish(&frame);
        Assert.Equal(1000, frame.CommandCount);
        DrawCommand last = frame.Commands[999];
        Assert.Equal("n999 \u00e9", System.Text.Encoding.UTF8.GetString(frame.Text + last.TextStart, last.TextLength));
        Assert.Equal(frame.TextLength, last.TextStart + last.TextLength);
    }

    [Fact]
    public void ClearingForgetsWhatWasDrawn()
    {
        DisplayCanvas canvas = Canvas();
        canvas.Text(0, 0, "gone", 20, s_white);
        canvas.Clear(new Colour(1, 2, 3));
        DisplayFrame frame = default;
        canvas.Finish(&frame);
        Assert.Equal(0, frame.CommandCount);
        Assert.Equal(0, frame.TextLength);
        Assert.Equal(0xFF030201u, frame.Back);
    }

    [Theory]
    [InlineData(3)]
    [InlineData(513)]
    [InlineData(float.NaN)]
    public void TextHasALeastAndAGreatestHeight(float height) =>
        Assert.Throws<ArgumentOutOfRangeException>(() => Canvas().Text(0, 0, "x", height, s_white));

    [Fact]
    public void DrawingAPageMakesNoGarbage()
    {
        DisplayBoard board = Ship("base:a").Board;
        new Displays("base", board).Register("a", new Page());
        board.Point(0, 100, 490, press: false);
        DisplayCanvas canvas = board.Displays[0].Canvas;
        var image = new DisplayImage(0, 1, 1);
        void Draw(double value)
        {
            canvas.Begin();
            using (canvas.Clip(0, 0, 100, 100))
            {
                canvas.Rectangle(0, 0, 50, 50, Gradient.Vertical(s_white, s_white), 5);
                canvas.Image(0, 0, 50, 50, image, tint: s_white);
            }
            canvas.Arc(256, 256, 100, -120, 120, 6, s_white);
            canvas.Line(0, 0, 10, 10, 2, s_white);
            canvas.Text(0, 0, "label", 38, s_white);
            canvas.Text(0, 0, $"{value:F3} of {value / 3:F2}", 38, s_white, TextAlign.Right);
            board.Finish(board.Displays[0]);
        }

        // Buffers grown and borrowed, and everything compiled.
        for (int i = 0; i < 100; ++i)
        {
            Draw(i * 1234.5678);
        }
        long before = GC.GetAllocatedBytesForCurrentThread();
        for (int i = 0; i < 100; ++i)
        {
            Draw(i * 1234.5678);
        }
        Assert.Equal(0, GC.GetAllocatedBytesForCurrentThread() - before);
    }

    [Fact]
    public void AReportHasTheCauseAndNotTheWrapping()
    {
        var wrapped = new System.Reflection.TargetInvocationException(new InvalidOperationException("broken"));
        string report = new FaultReport("testing", "mine 1.0.0", wrapped).ToString();

        Assert.StartsWith("System.InvalidOperationException: broken", report);
        Assert.DoesNotContain("TargetInvocationException", report);
        Assert.Contains("while testing", report);
        Assert.Contains("mod: mine 1.0.0", report);
        Assert.Contains("runtime: .NET", report);
    }

    [Fact]
    public void AReportKeepsTheEndOfALongDrawing()
    {
        DisplayBoard board = Board();
        DisplayState display = board.Displays[0];
        display.Canvas.Begin();
        for (int i = 0; i < 100; ++i)
        {
            display.Canvas.Text(i, 0, $"t{i}", 20, s_white);
        }
        string report = new FaultReport("testing", null, new Exception("x")).Displays(board, display).ToString();
        Assert.Contains("before it threw: 100, the last 40", report);
        Assert.Contains("\"t99\"", report);
        Assert.DoesNotContain("\"t59\"", report);
    }
}
