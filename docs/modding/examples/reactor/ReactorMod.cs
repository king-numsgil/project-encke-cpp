using Encke;

namespace Reactor;

public sealed record PlantConfig(double StartPower, double StartSeconds, double Gives, double Heat);

// What the reactor does, on every ship that has one: it takes power to start, and then
// gives power and heat. All of that goes through the ports in modules/plant.json, which are
// gauges here.
public sealed class ReactorSimMod : ISimMod
{
    private PlantConfig _config = null!;

    public void OnSimStart(SimContext context) => _config = context.Mod.ReadJson<PlantConfig>("config/plant.json");

    public void OnStep(in SimStep step)
    {
        foreach (SimShip ship in step.Ships)
        {
            // Null on a ship without the module.
            if (ship.Knob("reactor_run") is not { } run)
            {
                continue;
            }
            if (Read(ship, "reactor_trip") > 0)
            {
                // It holds all the heat it can. The ship only says so: stopping is up to
                // the reactor. It stays off until the pilot resets the cooling.
                ship.Turn(run, "OFF");
            }

            // Kept in a gauge, since the page shows it too. Once it runs it needs nothing,
            // and before that it needs a bank all the way.
            double started = Read(ship, "reactor_started");
            bool powered = Read(ship, "reactor_feed") > 0;
            started = !run.IsOn ? 0
                : started >= 1 ? 1
                : powered ? Math.Min(started + step.Seconds / _config.StartSeconds, 1)
                : 0;

            bool runs = started >= 1;
            ship.SetGauge("reactor_started", started);
            ship.SetGauge("reactor_draw", run.IsOn && !runs ? _config.StartPower : 0);
            ship.SetGauge("reactor_gives", runs ? _config.Gives : 0);
            ship.SetGauge("reactor_makes", runs ? _config.Heat : 0);
        }
    }

    private static double Read(SimShip ship, string gauge) => ship.Gauge(gauge)?.Value ?? 0;
}

public sealed class ReactorClientMod : IClientMod
{
    // "pages" in modules/plant.json asks for it, as reactor:reactor.
    public void OnClientStart(ClientContext context) => context.Displays.RegisterPanel("reactor", new ReactorPage());
}

// Its two switches, the first thing in its way, and what it gives and makes.
internal sealed class ReactorPage : IDisplayPage
{
    private static readonly Colour s_back = new(4, 10, 12);
    private static readonly Colour s_text = new(215, 228, 232);
    private static readonly Colour s_dim = new(95, 120, 128);
    private static readonly Colour s_good = new(80, 220, 140);
    private static readonly Colour s_bad = new(255, 160, 60);

    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(s_back);
        double started = Read(in ship, "reactor_started");
        bool powered = Read(in ship, "reactor_feed") > 0;
        bool tripped = Read(in ship, "reactor_trip") > 0;
        bool on = ship.Knob("reactor_run") is { IsOn: true };

        Switch(canvas, in ship, 40, "reactor_breaker", powered);
        Switch(canvas, in ship, 260, "reactor_run", started >= 1);

        (string status, Colour colour) = tripped ? ("OVERHEATED, RESET COOLING", s_bad)
            : started >= 1 ? powered ? ("RUNNING", s_good) : ("RUNNING, NOT CONNECTED", s_bad)
            : !powered ? ("NO BANK ON BUS B", s_bad)
            : on ? ("STARTING", s_bad)
            : ("READY", s_good);
        canvas.Text(40, 150, status, 40, colour);
        canvas.Outline(40, 205, 420, 24, 2, s_dim);
        canvas.Rectangle(40, 205, 420 * (float)started, 24, s_good);

        canvas.Text(40, 262, "GIVES", 22, s_dim);
        canvas.Text(40, 290, $"{Read(in ship, "reactor_gives") / 1e6:F1} MW", 36, s_text);

        // Heat stays in it as soon as too little coolant flows.
        double heat = Read(in ship, "reactor_heat");
        canvas.Text(260, 262, "HEAT", 22, s_dim);
        canvas.Text(260, 290, $"{heat * 100:F0}%", 36, heat > 0 ? s_bad : s_text);
        canvas.Text(480, 262, "COOLED TO", 22, s_dim);
        canvas.Text(480, 290, $"{Read(in ship, "reactor_cooled") / 1e6:F0} MW", 36, s_text);
    }

    private static double Read(in ShipInstruments ship, string gauge) => ship.Gauge(gauge)?.Value ?? 0;

    // Green once it does what it says, orange until then.
    private static void Switch(DisplayCanvas canvas, in ShipInstruments ship, float x, string name, bool fine)
    {
        if (ship.Knob(name) is not { } knob)
        {
            return;
        }
        Colour colour = !knob.IsOn ? s_dim : fine ? s_good : s_bad;
        bool pointed = canvas.Touch(x, 40, 200, 70, knob, knob.IsOn ? "OFF" : "ON");
        canvas.Rectangle(x, 40, 200, 70, pointed ? new Colour(34, 70, 80) : new Colour(16, 34, 40));
        canvas.Outline(x, 40, 200, 70, 3, colour);
        canvas.Text(x + 100, 58, knob.Label, 34, colour, TextAlign.Centre);
    }
}
