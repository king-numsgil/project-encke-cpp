namespace Encke.Base.Flight;

/// <summary>
/// Who flies each ship, and how its controls stand. Only the pilot can move
/// them, whatever anybody's computer says.
/// </summary>
public sealed class Helm
{
    private sealed class Post
    {
        public PlayerId Pilot;
        public FlightControls Controls = FlightControls.Centred(assist: true);
    }

    // Looked up, and never gone through: its order would mean nothing.
    private readonly Dictionary<ShipId, Post> _posts = [];

    /// <summary>Who is in the pilot's seat, or <see cref="PlayerId.None"/>.</summary>
    public PlayerId Pilot(ShipId ship) => PostOf(ship).Pilot;

    /// <summary>How the controls stand: centred while nobody is in the seat.</summary>
    public FlightControls Controls(ShipId ship) => PostOf(ship).Controls;

    /// <summary>Puts a player in a ship's seat.</summary>
    /// <returns>Whether it is now theirs: not if somebody else is in it.</returns>
    public bool Take(ShipId ship, PlayerId player)
    {
        Post post = PostOf(ship);
        if (post.Pilot != PlayerId.None && post.Pilot != player)
        {
            return false;
        }
        post.Pilot = player;
        return true;
    }

    /// <summary>
    /// Empties a ship's seat, if the player is in it. The controls centre, and
    /// flight assist stays as it was, so the ship stops turning or keeps its
    /// spin.
    /// </summary>
    public void Leave(ShipId ship, PlayerId player)
    {
        Post post = PostOf(ship);
        if (post.Pilot == player)
        {
            post.Pilot = PlayerId.None;
            post.Controls = FlightControls.Centred(post.Controls.Assist);
        }
    }

    /// <summary>Moves a ship's controls.</summary>
    /// <returns>Whether they moved: not unless the player is its pilot.</returns>
    public bool Fly(ShipId ship, PlayerId player, in FlightControls controls)
    {
        Post post = PostOf(ship);
        if (post.Pilot != player || player == PlayerId.None)
        {
            return false;
        }
        post.Controls = controls;
        return true;
    }

    private Post PostOf(ShipId ship)
    {
        if (!_posts.TryGetValue(ship, out Post? post))
        {
            post = new Post();
            _posts.Add(ship, post);
        }
        return post;
    }
}
