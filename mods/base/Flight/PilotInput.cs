namespace Encke.Base.Flight;

/// <summary>
/// Turns the player's actions into commands for the ship they are in: the
/// client half of flying.
/// </summary>
internal sealed class PilotInput
{
    private readonly ModLog _log;

    private readonly InputAction _attitude;
    private readonly InputAction _thrust;
    private readonly InputAction _strafe;
    private readonly InputAction _boost;
    private readonly InputAction _toggleAssist;

    private readonly CommandSender<TakeSeat> _takeSeat;
    private readonly CommandSender<LeaveSeat> _leaveSeat;
    private readonly CommandSender<FlyShip> _flyShip;

    // The ship whose seat was asked for last, and what the pilot has flight
    // assist set to.
    private ShipId _seat = ShipId.None;
    private bool _assist = true;

    public PilotInput(ClientContext context)
    {
        _log = context.Mod.Log;

        _attitude = context.Input.Action("attitude");
        _thrust = context.Input.Action("thrust");
        _strafe = context.Input.Action("strafe");
        _boost = context.Input.Action("boost");
        _toggleAssist = context.Input.Action("toggle_flight_assist");

        _takeSeat = context.Commands.Sender<TakeSeat>("take_seat");
        _leaveSeat = context.Commands.Sender<LeaveSeat>("leave_seat");
        _flyShip = context.Commands.Sender<FlyShip>("fly_ship");
    }

    /// <summary>Sends what changed about the seat, and how the controls are held.</summary>
    public void Update(in PlayerInput input)
    {
        ShipId seat = input.InSeat ? input.Ship : ShipId.None;
        if (seat != _seat)
        {
            if (_seat != ShipId.None)
            {
                _leaveSeat.Send(new LeaveSeat(_seat));
            }
            if (seat != ShipId.None)
            {
                _takeSeat.Send(new TakeSeat(seat));
            }
            _seat = seat;
        }
        if (seat == ShipId.None)
        {
            return;
        }

        if (_toggleAssist.Fired > 0)
        {
            _assist = !_assist;
            _log.Info($"flight assist: {(_assist ? "on" : "off")}");
        }

        // The actions are as a stick reports them, back and down positive:
        // back on the stick raises the nose, and strafing up is minus Y.
        _flyShip.Send(new FlyShip(seat, new FlightControls(
            Turn: new Vec3(_attitude.Y, _attitude.Z, _attitude.X),
            Thrust: _thrust.X,
            Boost: _boost.Active,
            Right: _strafe.X,
            Up: -_strafe.Y,
            Assist: _assist)));
    }
}
