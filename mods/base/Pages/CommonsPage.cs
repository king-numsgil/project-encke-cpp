namespace Encke.Base.Pages;

/// <summary>
/// What the wall of the commons shows while nobody asks anything of it: a galaxy turning in
/// its halo, and the ship's name. Off duty, so it is in the ship's own brand and not in the
/// cockpit's colours.
/// </summary>
/// <param name="font">What the name is written in.</param>
/// <param name="glow">A white glow that fades out at its edge, to tint.</param>
internal sealed class CommonsPage(DisplayFont font, DisplayImage glow) : IDisplayPage
{
    private static readonly Colour s_back = new(3, 3, 7);
    private static readonly Colour s_halo = new(44, 30, 96);
    private static readonly Colour s_inner = new(255, 170, 130);
    private static readonly Colour s_outer = new(140, 112, 255);
    private static readonly Colour s_bulge = new(255, 196, 160);
    private static readonly Colour s_core = new(255, 246, 238);
    private static readonly Colour s_name = new(176, 170, 208);

    // In units, of which there are 512 from top to bottom.
    private const float DiscRadius = 380;
    private const float HaloRadius = 430;
    private const float BulgeRadius = 105;
    private const float CoreRadius = 34;
    private const float LargestStar = 5;
    private const float Margin = 30;
    private const float NameHeight = 30;

    // Every so many stars there is a cloud as well, which is what makes the arms milky. They
    // are fainter further out, where each lies by itself and would look like a bubble.
    private const int CloudEvery = 3;
    private const float CloudRadius = 50;
    private const float CloudAlpha = 22;
    private const float CloudFading = 0.75f;

    // The disc leans away from who looks, and to the side.
    private const float Lean = 0.42f;
    private static readonly (float Sin, float Cos) s_roll = MathF.SinCos(-0.32f);

    private readonly Galaxy _galaxy = new(stars: 1000, turn: 420);

    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(s_back);
        float x = canvas.Width / 2;
        float y = canvas.Height / 2;

        // The halo is round, whichever way the disc leans, and hard to see.
        Glow(canvas, x, y, HaloRadius, s_halo.WithAlpha(50));
        Glow(canvas, x, y, BulgeRadius, s_bulge.WithAlpha(80));

        // The planets' clock goes on through a save, and stands still when they do.
        double seconds = ship.Live.Clock;
        ReadOnlySpan<Galaxy.Star> stars = _galaxy.Stars;
        for (int i = 0; i < stars.Length; ++i)
        {
            ref readonly Galaxy.Star star = ref stars[i];
            Galaxy.Place place = _galaxy.At(in star, seconds);
            float across = DiscRadius * place.X;
            float down = DiscRadius * Lean * place.Y;
            float atX = x + across * s_roll.Cos - down * s_roll.Sin;
            float atY = y + across * s_roll.Sin + down * s_roll.Cos;
            Colour colour = Between(s_inner, s_outer, star.Radius);
            if (i % CloudEvery == 0)
            {
                Glow(canvas, atX, atY, CloudRadius, colour.WithAlpha((byte)(CloudAlpha * place.Light * (1 - CloudFading * star.Radius))));
            }
            float size = LargestStar * star.Size;
            canvas.Rectangle(atX - size / 2, atY - size / 2, size, size, colour.WithAlpha((byte)(255 * place.Light)), size / 2);
        }
        Glow(canvas, x, y, CoreRadius, s_core);

        canvas.Text(Margin, canvas.Height - Margin - NameHeight, "Vera Rubin", NameHeight, s_name, font: font);
    }

    private void Glow(DisplayCanvas canvas, float x, float y, float radius, Colour colour) =>
        canvas.Image(x - radius, y - radius, 2 * radius, 2 * radius, glow, tint: colour);

    private static Colour Between(Colour from, Colour to, float part) => new(
        (byte)float.Lerp(from.R, to.R, part), (byte)float.Lerp(from.G, to.G, part), (byte)float.Lerp(from.B, to.B, part));
}
