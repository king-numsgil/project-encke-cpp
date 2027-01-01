using Encke.Base.Pages;

namespace Encke.Tests;

public class GalaxyTests
{
    private const double Turn = 420;
    private static readonly Galaxy s_galaxy = new(480, Turn);

    private static double Distance(in Galaxy.Place a, in Galaxy.Place b) => Math.Sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y));

    [Fact]
    public void OuterStarsAreAsFastAsThoseFurtherIn()
    {
        double full = s_galaxy.SpeedAt(1);
        foreach (Galaxy.Star star in s_galaxy.Stars)
        {
            double moved = Distance(s_galaxy.At(in star, 100), s_galaxy.At(in star, 100.1)) / 0.1;
            Assert.Equal(s_galaxy.SpeedAt(star.Radius), moved, 0.02 * full);
            if (star.Radius > 0.5)
            {
                // By what shines alone they would be a third slower at the edge.
                Assert.InRange(moved, 0.9 * full, 1.02 * full);
            }
        }
    }

    [Fact]
    public void AStarComesRoundAndStaysInTheDisc()
    {
        var edge = new Galaxy.Star(1, 0.5, 1);
        Assert.Equal(0, Distance(s_galaxy.At(in edge, 0), s_galaxy.At(in edge, Turn)), 0.001);
        Assert.All(s_galaxy.Stars.ToArray(), star =>
        {
            Assert.InRange(star.Radius, 0.02f, 1);
            // A month in, as a saved universe might be.
            Galaxy.Place place = s_galaxy.At(in star, 2.6e6);
            Assert.Equal(star.Radius, Math.Sqrt(place.X * place.X + place.Y * place.Y), 0.001);
            Assert.InRange(place.Light, 0.11f, 1);
        });
    }
}
