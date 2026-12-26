using Encke;

namespace Brittle;

public sealed class BrittleClientMod : IClientMod
{
    public void OnClientStart(ClientContext context)
    {
        context.Displays.Register("speed", new SpeedPage());
        context.Displays.ShowAtStart("seat_centre", "brittle:speed");
    }
}

/// <summary>Throws over 100 m/s, after drawing its title, with an inner exception and some data.</summary>
internal sealed class SpeedPage : IDisplayPage
{
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Text(10, 20, "SPEED", 40, new Colour(255, 255, 255));
        if (ship.Live.Speed > 100)
        {
            throw new InvalidOperationException("too fast", new ArgumentException("the cause")) { Data = { ["limit"] = 100 } };
        }
    }
}
