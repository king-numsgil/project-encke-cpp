using Encke.Wire;

namespace Encke;

/// <summary>
/// What the player at this computer does with their keys, mouse and joysticks,
/// in <see cref="ClientContext.Input"/>. A mod reads actions, such as
/// <c>thrust</c>, and never keys: the player decides which control does what.
/// </summary>
public sealed class Input
{
    private readonly InputActions _actions;

    internal Input(InputActions actions) => _actions = actions;

    /// <summary>
    /// An action, by its name in <c>assets/input/default.json</c>. Get it once,
    /// as the client half starts, and keep it: it stays good when the player
    /// changes their bindings.
    /// </summary>
    /// <param name="name">Its name, such as <c>thrust</c>.</param>
    /// <exception cref="ArgumentException">There is no such action.</exception>
    public InputAction Action(string name)
    {
        ArgumentNullException.ThrowIfNull(name);
        return _actions.Find(name);
    }
}

/// <summary>
/// An action, as it stands this frame. It is idle whenever its context is off:
/// the ship's while the player is not in the seat, say.
/// </summary>
public sealed class InputAction
{
    internal InputAction(string name) => Name = name;

    /// <summary>Its name in the bindings.</summary>
    public string Name { get; }

    /// <summary>
    /// Its value, or the first of up to three. A lever or stick axis is -1 to
    /// 1, though several controls on one action add up and can pass that; a
    /// button is 0 or 1.
    /// </summary>
    public float X { get; internal set; }

    /// <summary>The second, of an action with two or three; 0 otherwise.</summary>
    public float Y { get; internal set; }

    /// <summary>The third, of an action with three; 0 otherwise.</summary>
    public float Z { get; internal set; }

    /// <summary>Whether a button is held, or an axis is off its centre.</summary>
    public bool Active { get; internal set; }

    /// <summary>How many times it was pressed since the last frame, for what happens once a press.</summary>
    public int Fired { get; internal set; }
}

/// <summary>The player and what they are at, in <see cref="IClientMod.OnInput"/>.</summary>
/// <param name="Player">The player at this computer.</param>
/// <param name="Ship">The ship they are aboard, or <see cref="ShipId.None"/> if none that can be flown.</param>
/// <param name="InSeat">Whether they are in its pilot's seat as far as the camera goes. The simulation decides whether the seat is theirs.</param>
public readonly record struct PlayerInput(PlayerId Player, ShipId Ship, bool InSeat);

/// <summary>Every action asked for, and where the engine keeps each.</summary>
internal sealed unsafe class InputActions
{
    private readonly List<InputAction> _actions = [];

    // The engine's place for each of _actions; -1 for one it no longer has.
    private readonly List<int> _places = [];
    private string[] _names = [];

    /// <summary>What the engine has now, in its order. Again whenever the bindings change.</summary>
    public void SetNames(string[] names)
    {
        _names = names;
        for (int i = 0; i < _actions.Count; ++i)
        {
            _places[i] = Array.IndexOf(_names, _actions[i].Name);
        }
    }

    public InputAction Find(string name)
    {
        if (_actions.Find(a => a.Name == name) is { } known)
        {
            return known;
        }
        int place = Array.IndexOf(_names, name);
        if (place < 0)
        {
            throw new ArgumentException($"there is no action \"{name}\"; there are {string.Join(", ", _names)}", nameof(name));
        }
        var action = new InputAction(name);
        _actions.Add(action);
        _places.Add(place);
        return action;
    }

    public void Take(ActionValue* values, int count)
    {
        for (int i = 0; i < _actions.Count; ++i)
        {
            int place = _places[i];
            ActionValue value = place >= 0 && place < count ? values[place] : default;
            InputAction action = _actions[i];
            action.X = value.X;
            action.Y = value.Y;
            action.Z = value.Z;
            action.Active = value.Active;
            action.Fired = (int)value.Fired;
        }
    }
}
