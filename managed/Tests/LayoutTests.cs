using Encke.Wire;

namespace Encke.Tests;

// Without an engine every letter is half as wide as its line is high: 10 units at a height of 20.
public unsafe class LayoutTests
{
    private static readonly ShipId s_ship = new(1);
    private static readonly BlockLook s_box = new(new Colour(255, 255, 255));
    private static readonly LayoutStyle s_style = new() { TextHeight = 20, ButtonPadding = new Sides(10, 5), CardPadding = 10 };

    private sealed class Page(Action<DisplayCanvas> draw) : IDisplayPage
    {
        public void Draw(DisplayCanvas canvas, in ShipInstruments ship) => draw(canvas);
    }

    private static Knob Knob(params string[] positions) => new(new KnobPlan("knob", "KNOB", positions, positions[0]), s_ship, 0, null);

    private static DrawCommand[] Commands(DisplayCanvas canvas)
    {
        DisplayFrame frame = default;
        canvas.Finish(&frame);
        return new ReadOnlySpan<DrawCommand>(frame.Commands, frame.CommandCount).ToArray();
    }

    private static string[] Texts(DisplayCanvas canvas)
    {
        DisplayFrame frame = default;
        canvas.Finish(&frame);
        string all = System.Text.Encoding.UTF8.GetString(frame.Text, frame.TextLength);
        return [.. Commands(canvas).Where(c => c.Kind == DrawKind.Text).Select(c => all.Substring(c.TextStart, c.TextLength))];
    }

    // Lays out on an empty canvas of 400 by 300.
    private static DisplayCanvas Laid(Action<DisplayLayout> blocks, float gap = 0, Sides padding = default, float scale = 1)
    {
        var canvas = new DisplayCanvas(400, 300, null, scale);
        canvas.Begin();
        using (DisplayLayout ui = canvas.Layout(s_style, gap: gap, padding: padding))
        {
            blocks(ui);
        }
        return canvas;
    }

    // Left, top, width and height of every rectangle.
    private static (float, float, float, float)[] Boxes(DisplayCanvas canvas) =>
        [.. Commands(canvas).Where(c => c.Kind == DrawKind.Rectangle).Select(c => (c.X0, c.Y0, c.X1 - c.X0, c.Y1 - c.Y0))];

    private static void Box(DisplayLayout ui, BlockSize? width = null, BlockSize? height = null)
    {
        using (ui.Column(width: width, height: height, look: s_box))
        {
        }
    }

    [Fact]
    public void BlocksShareWhatTheOthersLeave()
    {
        DisplayCanvas canvas = Laid(
            ui =>
            {
                Box(ui, height: 40);
                using (ui.Row(gap: 10, height: BlockSize.Fill))
                {
                    Box(ui, 50, 20);
                    Box(ui, BlockSize.Fill, BlockSize.Fill);
                    Box(ui, BlockSize.Share(3), 30);
                }
                Box(ui, 100, BlockSize.Share(1));
            },
            gap: 10, padding: new Sides(20, 10));

        // 360 by 280 inside. Of its height 220 is shared by two, and of the row's width 290 by 1 and 3.
        Assert.Equal(
            [
                (20, 10, 360, 40),
                (20, 60 + 45, 50, 20),
                (80, 60, 72, 110),
                (162, 60 + 40, 218, 30),
                (20, 180, 100, 110),
            ],
            Boxes(canvas).Select(b => ((int)b.Item1, (int)b.Item2, (int)Math.Round(b.Item3), (int)b.Item4)));
    }

    [Fact]
    public void BlocksThatFitAreAsLargeAsWhatIsInThem()
    {
        DisplayCanvas canvas = Laid(ui =>
        {
            using (ui.Row(across: BlockAlign.End))
            {
                using (ui.Column(padding: new Sides(5, 6, 7, 8), gap: 4, look: s_box))
                {
                    ui.Text("four");
                    ui.Text("sixsix");
                }
                ui.Space(BlockSize.Fill);
                Box(ui, 30, 30);
            }
        });
        Assert.Equal([(0, 0, 72, 58), (370, 28, 30, 30)], Boxes(canvas));
    }

    [Fact]
    public void BlocksGoToTheMiddleOrTheEnd()
    {
        DisplayCanvas canvas = Laid(ui =>
        {
            using (ui.Column(height: 100, across: BlockAlign.Centre, along: BlockAlign.End))
            {
                Box(ui, 40, 20);
            }
            using (ui.Row(height: 100, across: BlockAlign.Start, along: BlockAlign.Centre))
            {
                Box(ui, 40, 20);
                Box(ui, 40, 20);
            }
        });
        Assert.Equal([(180, 80, 40, 20), (160, 100, 40, 20), (200, 100, 40, 20)], Boxes(canvas));
    }

    [Fact]
    public void TextWrapsAndPushesDownWhatComesAfter()
    {
        // 100 units are ten letters, and the space at a line's end needs no room.
        DisplayCanvas canvas = Laid(ui =>
        {
            using (ui.Column(width: 100))
            {
                ui.Text("one two three\nfour  incomprehensibly");
                Box(ui, height: 10);
                ui.Text("");
                Box(ui, height: 10);
            }
        });
        Assert.Equal(["one two", "three", "four", "incomprehe", "nsibly"], Texts(canvas));
        Assert.Equal([0f, 20, 40, 60, 80], Commands(canvas).Where(c => c.Kind == DrawKind.Text).Select(c => c.Y0));
        Assert.Equal([100f, 130], Boxes(canvas).Select(b => b.Item2));
    }

    [Fact]
    public void TextInARowWrapsInWhatIsLeft()
    {
        DisplayCanvas canvas = Laid(ui =>
        {
            using (ui.Row(width: 150, look: s_box))
            {
                Box(ui, 50, 10);
                ui.Text("one two three", align: TextAlign.Right);
            }
        });
        Assert.Equal(["one two", "three"], Texts(canvas));
        Assert.All(Commands(canvas).Where(c => c.Kind == DrawKind.Text), c => Assert.Equal(150, c.X0));
        Assert.Equal((0, 0, 150, 40), Boxes(canvas)[0]);
    }

    [Fact]
    public void ATextAsWideAsItWantsIsNotWrappedAtAnyScale()
    {
        // Its width is added up in texels and its room in units: neither rounding may cost a word.
        foreach (float scale in (float[])[0.5f, 1, 1.3f, 1.7f, 2])
        {
            for (int height = 15; height < 40; ++height)
            {
                DisplayCanvas canvas = Laid(
                    ui =>
                    {
                        using (ui.Row(gap: 3.3f, padding: 7.7f))
                        {
                            ui.Text("one", height);
                            ui.Text("two three four", height);
                        }
                    },
                    scale: scale);
                if (canvas.TextWidth("onetwo three four", height) < 380)
                {
                    Assert.Equal(2, Texts(canvas).Length);
                }
            }
        }
    }

    [Fact]
    public void EdgesAreOnWholeTexels()
    {
        DisplayCanvas canvas = Laid(
            ui =>
            {
                using (ui.Row())
                {
                    Box(ui, BlockSize.Fill, 10);
                    Box(ui, BlockSize.Fill, 10);
                    Box(ui, BlockSize.Fill, 10);
                }
            },
            scale: 0.5f);
        (float X, float, float Width, float)[] boxes = Boxes(canvas);
        Assert.All(boxes, b => Assert.Equal((0, 0), (b.X % 2, b.Width % 2)));
        Assert.Equal(boxes[1].X, boxes[0].X + boxes[0].Width);
        Assert.Equal(400, boxes[2].X + boxes[2].Width);
    }

    [Fact]
    public void AChoiceHasAButtonForEachPositionAsWideAsTheWidest()
    {
        Knob knob = Knob("A", "LONG");
        DisplayCanvas canvas = Laid(ui =>
        {
            using (ui.Row())
            {
                ui.Choice(knob, gap: 6);
            }
        });
        Assert.Equal([(0, 0, 60, 30), (66, 0, 60, 30)], Boxes(canvas));
        Assert.Equal(["A", "LONG"], Texts(canvas));
        Assert.Equal((knob, 1), (canvas.At(70, 10)!.Value.Knob, canvas.At(70, 10)!.Value.Index));
        Assert.Null(canvas.At(63, 10));

        // The one it stands at has the accent.
        uint[] fills = [.. Commands(canvas).Where(c => c.Kind == DrawKind.Rectangle).Select(c => c.Colour)];
        Assert.Equal([s_style.Accent.From.Packed, s_style.Surface.From.Packed], fills);
    }

    [Fact]
    public void AToggleTurnsItsKnobToWhatItIsNot()
    {
        Knob knob = Knob("OFF", "ON");
        Assert.Equal(1, Laid(ui => ui.Toggle(knob)).At(10, 10)!.Value.Index);
        knob.Set(1);
        Assert.Equal(0, Laid(ui => ui.Toggle(knob)).At(10, 10)!.Value.Index);
        Assert.Throws<ArgumentException>(() => Laid(ui => ui.Button(knob, "HALF")));
    }

    [Fact]
    public void APictureKeepsItsProportions()
    {
        var image = new DisplayImage(0, 200, 100);
        DisplayCanvas canvas = Laid(ui =>
        {
            ui.Image(image);
            ui.Image(image, width: 50);
            ui.Image(image, height: 50);
            ui.Image(image, width: BlockSize.Fill, height: 10);
        });
        Assert.Equal(
            [(200f, 100f), (50, 25), (100, 50), (400, 10)],
            Commands(canvas).Select(c => (c.X1 - c.X0, c.Y1 - c.Y0)));
    }

    [Fact]
    public void MistakesAreNamed()
    {
        var canvas = new DisplayCanvas(400, 300);
        canvas.Begin();
        DisplayLayout ui = canvas.Layout(s_style);
        Assert.Throws<InvalidOperationException>(() => canvas.Layout(s_style));
        Assert.Throws<ArgumentException>(() => ui.Scroll(new string('a', 65)));
        Assert.Throws<ArgumentOutOfRangeException>(() => ui.Text("x", 3));
        Assert.Throws<ArgumentOutOfRangeException>(() => ui.Space(-1));
        Assert.Throws<ArgumentOutOfRangeException>(() => ui.Space(BlockSize.Share(0)));
        ui.Dispose();
        ui.Dispose();
        Assert.Throws<InvalidOperationException>(() => ui.Text("late"));

        // One that a page never closed is not in the next frame's way.
        canvas.Layout(s_style);
        canvas.Begin();
        canvas.Layout(s_style).Dispose();
    }

    [Fact]
    public void ClosingABlockClosesWhatWasLeftOpenInIt()
    {
        DisplayCanvas canvas = Laid(ui =>
        {
            LayoutBlock inner;
            using (ui.Row())
            {
                inner = ui.Column(width: 10);
            }
            Box(ui, height: 10);
            inner.Dispose();
            Box(ui, height: 10);
        });
        Assert.Equal([(0, 0, 400, 10), (0, 10, 400, 10)], Boxes(canvas));
    }

    // A ship with two displays of 512 by 460 that show a page of boxes, 100 high and 10 apart.
    private sealed class Listed
    {
        public readonly List<ShipUpdate> Updates = [];
        public readonly ShipDisplays Ships;
        public readonly CommandQueue Commands = new();
        public readonly DisplayBoard Board;
        public int Count = 10;

        public Listed()
        {
            Ships = new ShipDisplays(Updates);
            var knobs = new ShipKnobs();
            Ships.Add(s_ship, [new ShipDisplayPlan("left", 0, "l", 1, 1, "base:list"), new ShipDisplayPlan("right", 0, "r", 1, 1, "base:list")], [], knobs,
                new ShipGauges());
            Ships.Listen(Commands);
            knobs.Listen(Commands);
            Commands.Seal();
            Board = new DisplayBoard(Ships.Of(s_ship).ToArray().Select(d => new DisplayState(d.Name, 512, 512, d)), s_ship, Ships, Commands);
            var displays = new Displays("base", Board);
            displays.Register("list", new Page(List));
            displays.Register("other", new Page(List));
        }

        public float At => Ships.Of(s_ship)[0].ScrollOf("base:list", "boxes");

        private void List(DisplayCanvas canvas)
        {
            using DisplayLayout ui = canvas.Layout(s_style);
            using (ui.Scroll("boxes", gap: 10))
            {
                for (int i = 0; i < Count; ++i)
                {
                    Box(ui, height: 100);
                }
            }
        }

        // The boxes in view, without the tabs and the bar.
        public (float, float, float, float)[] Draw(int display = 0)
        {
            DisplayState state = Board.Displays[display];
            state.Canvas.Begin();
            Board.Showing(state)!.Page.Draw(state.Canvas, default);
            (float, float, float, float)[] boxes = [.. Boxes(state.Canvas).Where(b => b.Item4 == 100)];
            Board.Finish(state);
            return boxes;
        }

        public void Point(float x, float y, bool press = false, float notches = 0)
        {
            Draw();
            Board.Point(0, x, y, press, notches);
            Commands.Deliver();
        }
    }

    [Fact]
    public void TheWheelScrollsTheListThatIsPointedAt()
    {
        var list = new Listed();

        // 1090 high in 460: what is under its edge is not drawn at all.
        Assert.Equal([0f, 110, 220, 330, 440], list.Draw().Select(b => b.Item2));
        Assert.Equal(512 - 24, list.Draw()[0].Item3);

        list.Point(100, 100, notches: -1);
        Assert.Equal(DisplayLayout.Notch, list.At);
        Assert.Equal(-DisplayLayout.Notch, list.Draw()[0].Item2);

        // The other display has the same page, and a list of its own.
        Assert.Equal(0, list.Draw(1)[0].Item2);

        // It ends at its ends, and elsewhere the wheel does nothing.
        list.Point(100, 100, notches: -100);
        Assert.Equal(1090 - 460, list.At);
        list.Point(100, 480, notches: 100);
        Assert.Equal(1090 - 460, list.At);
        list.Point(100, 100, notches: 100);
        Assert.Equal(0, list.At);
    }

    [Fact]
    public void NotchesBeforeOneStepAddUp()
    {
        var list = new Listed();
        list.Draw();
        list.Board.Point(0, 100, 100, false, -1);
        list.Board.Point(0, 100, 100, false, -2);
        Assert.Equal(0, list.At);
        list.Commands.Deliver();
        Assert.Equal(3 * DisplayLayout.Notch, list.At);
    }

    [Fact]
    public void ThePartsOfTheBarScrollAPageEachWay()
    {
        var list = new Listed();
        list.Point(500, 450, press: true);
        Assert.Equal(0.85f * 460, list.At, 0.01f);
        list.Point(500, 450, press: true);
        Assert.Equal(1090 - 460, list.At);
        list.Point(500, 450, press: true);
        Assert.Equal(1090 - 460, list.At);
        list.Point(500, 2, press: true);
        list.Point(500, 2, press: true);
        Assert.Equal(0, list.At);
    }

    [Fact]
    public void AListThatHasBecomeShorterIsShownToItsEnd()
    {
        var list = new Listed();
        list.Point(100, 100, notches: -100);
        list.Count = 5;
        Assert.Equal(460 - 540, list.Draw()[0].Item2);

        // And goes on from there, not from where it was.
        list.Point(100, 100, notches: 1);
        Assert.Equal(80 - DisplayLayout.Notch, list.At);

        // One that has room for all of it has no bar, and does not scroll.
        list.Count = 2;
        Assert.Equal(0, list.Draw()[0].Item2);
        list.Point(100, 100, notches: -1);
        Assert.Equal(80 - DisplayLayout.Notch, list.At);
        list.Count = 5;
        Assert.Equal(-(80 - DisplayLayout.Notch), list.Draw()[0].Item2);
    }

    [Fact]
    public void AScrollGoesOverTheBusAndNonsenseDoesNot()
    {
        var list = new Listed();
        CommandSender<ScrollList> sender = ShipDisplays.Scroller(list.Commands);
        void Send(ScrollList command)
        {
            sender.Send(command);
            list.Commands.Deliver();
        }
        ScrollList good = ShipDisplays.Ask(s_ship, 0, "base:list", "boxes", 50);
        Send(good with { Display = 2 });
        Send(good with { Display = -1 });
        Send(good with { Ship = new ShipId(9) });
        Send(good with { PageLength = 65 });
        Send(good with { ListLength = 0 });
        Send(good with { To = -1 });
        Send(good with { To = float.NaN });
        Send(good with { To = float.PositiveInfinity });
        // A page that is not up, as when it has just been changed.
        Send(ShipDisplays.Ask(s_ship, 0, "base:other", "boxes", 50));
        Assert.Empty(list.Updates);

        Send(good);
        Send(good);
        Assert.Equal([new ShipUpdate(s_ship, UpdateKind.Scroll, 0, 50, "base:list", "boxes")], list.Updates);
        Assert.Equal(50, list.At);
    }

    [Fact]
    public void ADisplayRemembersTheLastListsAlone()
    {
        ShipDisplay display = new Listed().Ships.Of(s_ship)[0];
        for (int i = 0; i < ShipDisplay.MostScrolls + 1; ++i)
        {
            display.Scroll("base:list", $"{i}", 10);
            display.Scroll("base:list", "0", 20 + i);
        }
        Assert.Equal(ShipDisplay.MostScrolls, display.Scrolls.Count);
        Assert.Equal((52f, 0f, 10f), (display.ScrollOf("base:list", "0"), display.ScrollOf("base:list", "1"), display.ScrollOf("base:list", "2")));

        // One back at its top is as one that was never scrolled.
        display.Scroll("base:list", "0", 0);
        Assert.Equal(ShipDisplay.MostScrolls - 1, display.Scrolls.Count);
    }

    [Fact]
    public void ABlockOutOfViewCannotBeTouched()
    {
        Knob knob = Knob("A", "B");
        DisplayCanvas canvas = Laid(ui =>
        {
            using (ui.Scroll("list", height: 50))
            {
                Box(ui, height: 40);
                ui.Button(knob, "B");
            }
        });
        Assert.NotNull(canvas.At(10, 45));
        Assert.Null(canvas.At(10, 55));
    }

    [Fact]
    public void LayingOutMakesNoGarbage()
    {
        var canvas = new DisplayCanvas(400, 300);
        Knob knob = Knob("A", "B");
        void Draw(double value)
        {
            canvas.Begin();
            using DisplayLayout ui = canvas.Layout(s_style, gap: 4);
            using (ui.Row(gap: 4))
            {
                ui.Text($"{value:F1} of it", font: null);
                ui.Choice(knob, width: BlockSize.Fill);
                ui.Toggle(knob);
            }
            using (ui.Scroll("list", gap: 4))
            {
                for (int i = 0; i < 20; ++i)
                {
                    using (ui.Card())
                    {
                        ui.Text("some words that go on for more than one line, as these do \u00e9");
                    }
                }
            }
        }
        for (int i = 0; i < 100; ++i)
        {
            Draw(i * 12.3);
        }
        long before = GC.GetAllocatedBytesForCurrentThread();
        for (int i = 0; i < 100; ++i)
        {
            Draw(i * 12.3);
        }
        Assert.Equal(0, GC.GetAllocatedBytesForCurrentThread() - before);
    }
}
