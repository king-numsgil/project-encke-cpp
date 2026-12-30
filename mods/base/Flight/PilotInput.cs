namespace Encke.Base.Flight;

/// <summary>
/// Turns the player's actions into commands for the ship they are in: the
/// client half of flying.
/// </summary>
internal sealed class PilotInput
{
    private readonly InputAction _attitude;
    private readonly InputAction _thrust;
    private readonly InputAction _strafe;
    private readonly InputAction _boost;
    private readonly InputAction _toggleAssist;

    private readonly CommandSender<TakeSeat> _takeSeat;
    private readonly CommandSender<LeaveSeat> _leaveSeat;
    private readonly CommandSender<FlyShip> _flyShip;
    private readonly CommandSender<ToggleAssist> _switchAssist;

    // The ship whose seat was asked for last.
    private ShipId _seat = ShipId.None;

    public PilotInput(ClientContext context)
    {
        _attitude = context.Input.Action("attitude");
        _thrust = context.Input.Action("thrust");
        _strafe = context.Input.Action("strafe");
        _boost = context.Input.Action("boost");
        _toggleAssist = context.Input.Action("toggle_flight_assist");

        _takeSeat = context.Commands.Sender<TakeSeat>("take_seat");
        _leaveSeat = context.Commands.Sender<LeaveSeat>("leave_seat");
        _flyShip = context.Commands.Sender<FlyShip>("fly_ship");
        _switchAssist = context.Commands.Sender<ToggleAssist>("toggle_assist");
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

        // The simulation has the switch, which is the ship's and saved with her.
        if (_toggleAssist.Fired > 0)
        {
            _switchAssist.Send(new ToggleAssist(seat));
        }

        // The actions are as a stick reports them, back and down positive:
        // back on the stick raises the nose, and strafing up is minus Y.
        _flyShip.Send(new FlyShip(seat, new FlightControls(
            Turn: new Vec3(_attitude.Y, _attitude.Z, _attitude.X),
            Thrust: _thrust.X,
            Boost: _boost.Active,
            Right: _strafe.X,
            Up: -_strafe.Y,
            Assist: true)));
    }
}
