using Encke;

namespace Dimmer;

public sealed class DimmerClientMod : IClientMod
{
    public void OnClientStart(ClientContext context)
    {
        context.Displays.Register("speed", new SpeedPage());
        // A tab of the pilot's left control panel, where the patch puts it.
        context.Displays.RegisterPanel("lamp", new LampPage());
    }
}

// The lamp, which takes a moment to follow its knob. The patch in patches/ adds the
// knob and the gauge to the ship.
public sealed class DimmerSimMod : ISimMod
{
    // From dark to full in half a second.
    private const double PerSecond = 2;

    public void OnSimStart(SimContext context)
    {
    }

    public void OnStep(in SimStep step)
    {
        foreach (SimShip ship in step.Ships)
        {
            // Null on a ship that the patch does not change.
            if (ship.Knob("dimmer_speed_light") is not { } knob || ship.Gauge("dimmer_glow") is not { } glow)
            {
                continue;
            }
            double wanted = knob.Position switch
            {
                "OFF" => 0,
                "LOW" => 0.35,
                _ => 1,
            };
            double most = PerSecond * step.Seconds;
            ship.SetGauge("dimmer_glow", glow.Value + Math.Clamp(wanted - glow.Value, -most, most));
        }
    }
}

// The lamp's switch, large: a button for each position.
internal sealed class LampPage : IDisplayPage
{
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        if (ship.Knob("dimmer_speed_light") is not { } light)
        {
            return;
        }
        float width = canvas.Width / light.Positions.Count;
        for (int i = 0; i < light.Positions.Count; ++i)
        {
            bool pointed = canvas.Touch(i * width + 10, 100, width - 20, 200, light, light.Positions[i]);
            bool on = light.Index == i;
            canvas.Rectangle(i * width + 10, 100, width - 20, 200, on ? new Colour(255, 200, 80) : pointed ? new Colour(90, 80, 50) : new Colour(45, 40, 25));
            canvas.Text((i + 0.5f) * width, 180, light.Positions[i], 40, on ? new Colour(0, 0, 0) : new Colour(255, 255, 255), TextAlign.Centre);
        }
    }
}

// The ship's speed, as bright as the lamp is.
internal sealed class SpeedPage : IDisplayPage
{
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        // Null on a ship that the patch does not change.
        double glow = ship.Gauge("dimmer_glow")?.Value ?? 1;
        var colour = new Colour(255, 200, 80, (byte)Math.Round(glow * 255));
        canvas.Text(canvas.Width / 2, 140, $"{ship.Held.Speed:F1}", 120, colour, TextAlign.Centre);

        if (ship.Knob("dimmer_speed_light") is { } light)
        {
            // A button that is always bright turns the light up.
            float x = canvas.Width / 2 - 100;
            bool pointed = canvas.Touch(x, 320, 200, 90, light, "HIGH");
            canvas.Rectangle(x, 320, 200, 90, pointed ? new Colour(90, 80, 50) : new Colour(45, 40, 25));
            canvas.Text(canvas.Width / 2, 345, "BRIGHT", 40, new Colour(255, 255, 255), TextAlign.Centre);
        }
    }
}
