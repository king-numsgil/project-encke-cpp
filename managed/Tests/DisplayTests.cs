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
        var ships = new ShipDisplays();
        ships.Add(s_ship, [new ShipDisplayPlan("left", 0, "seat_left", 1, 1, left), new ShipDisplayPlan("centre", 0, "seat_centre", 1, 1)]);
        var commands = new CommandQueue();
        ships.Listen(commands);
        commands.Seal();
        DisplayState[] states = [.. ships.Of(s_ship).ToArray().Select(d => new DisplayState(d.Name, 512, 512, d))];
        return (new DisplayBoard(states, ships, commands), commands);
    }

    private static DisplayBoard Board() => Ship().Board;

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
        DisplayCanvas canvas = Canvas();
        void Draw(double value)
        {
            canvas.Begin();
            canvas.Arc(256, 256, 100, -120, 120, 6, s_white);
            canvas.Line(0, 0, 10, 10, 2, s_white);
            canvas.Text(0, 0, "label", 38, s_white);
            canvas.Text(0, 0, $"{value:F3} of {value / 3:F2}", 38, s_white, TextAlign.Right);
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
