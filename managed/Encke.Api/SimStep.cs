namespace Encke;

/// <summary>One step of the simulation, in <see cref="ISimMod.OnStep"/>.</summary>
public readonly ref struct SimStep
{
    internal SimStep(ulong number, double seconds, ReadOnlySpan<SimShip> ships)
    {
        Number = number;
        Seconds = seconds;
        Ships = ships;
    }

    /// <summary>How many steps came before this one, those before the game was saved and loaded included.</summary>
    public ulong Number { get; }

    /// <summary>How much time the step covers, always the same: a sixtieth of a second.</summary>
    public double Seconds { get; }

    /// <summary>
    /// Every ship that can be flown, in the same order on every run. There may
    /// be none: a ship appears once its hull has loaded, some steps into the
    /// game.
    /// </summary>
    public ReadOnlySpan<SimShip> Ships { get; }
}

/// <summary>
/// A ship, during a step of the simulation. The objects are used again for the
/// next step, perhaps for another ship: keep the <see cref="Id"/>, not this.
/// </summary>
/// <remarks>
/// The ship's own frame has +Y ahead, toward the bow, +X to the pilot's left
/// and -Z toward the top of the pilot's head.
/// </remarks>
public sealed class SimShip
{
    private bool _flown;
    private FlightControls _controls;

    internal SimShip()
    {
    }

    /// <summary>Which ship it is.</summary>
    public ShipId Id { get; private set; }

    /// <summary>
    /// The star, planet or moon that pulls on it, whose sphere of influence it is in. It is
    /// another once the ship has flown past the edge of that, and then <see cref="Position"/>
    /// and <see cref="Velocity"/> jump, since they are about that one.
    /// </summary>
    public CelestialBody? Body { get; private set; }

    /// <summary>Where its origin is, in metres from the centre of <see cref="Body"/>, in the world's axes.</summary>
    public Vec3 Position { get; private set; }

    /// <summary>How its centre of mass moves about <see cref="Body"/>, in metres a second and the same axes.</summary>
    public Vec3 Velocity { get; private set; }

    /// <summary>How it turns, in radians a second about its own axes, by the right hand.</summary>
    public Vec3 Spin { get; private set; }

    /// <summary>Which way it points: from its own frame to the world's. Its bow is this, <see cref="Quat.Rotate"/> of +Y.</summary>
    public Quat Rotation { get; private set; }

    /// <summary>
    /// How its controls stand in this step. Hands off as the step begins, then
    /// whatever each mod's <see cref="ISimMod.OnControls"/> makes of it. The game puts
    /// there what the pilot asks, for the ships it flies.
    /// </summary>
    /// <remarks>
    /// They are asked for and no more: what comes of it is up to the engines, their fuel
    /// and their heat, and the game's ships do not answer at all without avionics.
    /// </remarks>
    /// <exception cref="InvalidOperationException">Set anywhere but in <see cref="ISimMod.OnControls"/>, where it may be too late.</exception>
    /// <exception cref="ArgumentException">Set to a number that is infinite or not a number.</exception>
    public FlightControls Controls
    {
        get => _controls;
        set
        {
            if (!ControlsOpen)
            {
                throw new InvalidOperationException($"the controls of {Id} can be set in OnControls only");
            }
            _controls = value.IsFinite ? value : throw new ArgumentException($"the controls of {Id} cannot stand at {value}");
        }
    }

    /// <summary>Whether this is the part of the step in which <see cref="Controls"/> can be set.</summary>
    internal bool ControlsOpen { get; set; }

    internal ShipKnobs? Knobs { get; init; }

    /// <summary>One of its knobs, as it stands in this step, or null if it has none of that name.</summary>
    /// <param name="name">Its name in the ship's plan, such as <c>battery</c>.</param>
    public Knob? Knob(string name) => Knobs?.Find(Id, name);

    /// <summary>
    /// Turns one of its knobs, at once, as a breaker does that trips. What a
    /// player or a page wants turned goes by a command instead.
    /// </summary>
    /// <param name="knob">Which, from <see cref="Knob"/>.</param>
    /// <param name="position">What to, one of its <see cref="Encke.Knob.Positions"/>.</param>
    /// <exception cref="ArgumentException">It is not one of this ship's, or has no such position.</exception>
    public void Turn(Knob knob, string position)
    {
        ArgumentNullException.ThrowIfNull(knob);
        ArgumentNullException.ThrowIfNull(position);
        if (Knob(knob.Name) != knob)
        {
            throw new ArgumentException($"the knob {knob.Name} is not one of {Id}'s", nameof(knob));
        }
        int index = knob.Find(position);
        knob.Set(index >= 0
            ? index
            : throw new ArgumentException($"the knob {knob.Name} has no position \"{position}\"; it has {string.Join(", ", knob.Positions)}", nameof(position)));
    }

    internal ShipGauges? Gauges { get; init; }

    /// <summary>One of its gauges, or null if it has none of that name: how one system reads another.</summary>
    /// <param name="name">Its name in the ship's plan, such as <c>avionics_live</c>.</param>
    public Gauge? Gauge(string name) => Gauges?.Find(Id, name);

    /// <summary>
    /// Sets one of its gauges, for pages and other systems to read. It keeps the
    /// value until it is set again. Pages hear of it once the step is over.
    /// </summary>
    /// <param name="name">Its name in the ship's plan.</param>
    /// <param name="value">What it reads from now on.</param>
    /// <exception cref="ArgumentException">The ship has no such gauge, or the value is infinite or not a number.</exception>
    public void SetGauge(string name, double value)
    {
        Gauge gauge = Gauge(name) ?? throw new ArgumentException($"{Id} has no gauge \"{name}\"", nameof(name));
        gauge.Set(double.IsFinite(value) ? value : throw new ArgumentException($"the gauge {name} of {Id} cannot read {value}", nameof(value)));
    }

    internal Vec3 Acceleration { get; private set; }
    internal Vec3 NextSpin { get; private set; }
    internal double Throttle { get; private set; }
    internal bool Boost { get; private set; }
    internal bool Assist { get; private set; }

    /// <summary>
    /// Runs its engines for this step. A ship that nobody flies in a step
    /// coasts: it keeps its velocity and its spin.
    /// </summary>
    /// <remarks>
    /// Once a step for each ship, by the mod that put it in the world. The game does it
    /// for the ships in its scenes; another mod flies those by their <see cref="Controls"/>.
    /// </remarks>
    /// <param name="acceleration">What the engines give, in metres a second squared and the ship's own frame.</param>
    /// <param name="spin">What <see cref="Spin"/> is to be at the end of the step. It is the caller's to keep it within reach.</param>
    /// <exception cref="InvalidOperationException">It has been flown in this step already.</exception>
    /// <exception cref="ArgumentException">A number is infinite or not a number.</exception>
    public void Fly(Vec3 acceleration, Vec3 spin)
    {
        if (_flown)
        {
            throw new InvalidOperationException($"{Id} has been flown in this step already; one mod can fly a ship");
        }
        if (!acceleration.IsFinite || !spin.IsFinite)
        {
            throw new ArgumentException($"{Id} cannot be flown with an acceleration of {acceleration} and a spin of {spin}");
        }
        _flown = true;
        Acceleration = acceleration;
        NextSpin = spin;
    }

    /// <summary>
    /// Says how its controls stand, for its instruments: the displays, through
    /// <see cref="ShipReadings"/>, and the dome. They keep it until told again.
    /// </summary>
    /// <param name="throttle">The throttle lever, -1 (full astern) to 1 (full ahead).</param>
    /// <param name="boost">Whether full ahead is the boosted thrust.</param>
    /// <param name="assist">Whether flight assist is on.</param>
    public void ShowControls(double throttle, bool boost, bool assist)
    {
        Throttle = throttle;
        Boost = boost;
        Assist = assist;
    }

    /// <summary>Takes a ship as the engine has it, coasting.</summary>
    internal void Begin(in Wire.ShipStep ship, CelestialBody? body = null)
    {
        Body = body;
        _flown = false;
        Id = new ShipId(ship.Ship);
        Position = new Vec3(ship.PositionX, ship.PositionY, ship.PositionZ);
        Velocity = new Vec3(ship.VelocityX, ship.VelocityY, ship.VelocityZ);
        Spin = new Vec3(ship.SpinX, ship.SpinY, ship.SpinZ);
        Rotation = new Quat(ship.RotationW, ship.RotationX, ship.RotationY, ship.RotationZ);
        ControlsOpen = false;
        _controls = FlightControls.Centred(ship.Assist);
        Acceleration = default;
        NextSpin = Spin;
        Throttle = ship.Throttle;
        Boost = ship.Boost;
        Assist = ship.Assist;
    }

    /// <summary>Gives the engine what was decided.</summary>
    internal void End(ref Wire.ShipStep ship)
    {
        ship.AccelerationX = Acceleration.X;
        ship.AccelerationY = Acceleration.Y;
        ship.AccelerationZ = Acceleration.Z;
        ship.SpinX = NextSpin.X;
        ship.SpinY = NextSpin.Y;
        ship.SpinZ = NextSpin.Z;
        ship.Throttle = Throttle;
        ship.Boost = Boost;
        ship.Assist = Assist;
    }
}
