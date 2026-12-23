namespace Encke;

/// <summary>A page of a ship's display. Registered through <see cref="Displays.Register"/>.</summary>
public interface IDisplayPage
{
    /// <summary>
    /// Draws the page, all of it, on an empty canvas. Called on the main thread
    /// every frame for each display that shows the page, and not at all while
    /// none does.
    /// </summary>
    /// <remarks>
    /// Draw from the arguments alone where you can, and allocate nothing:
    /// garbage made every frame ends in a stutter. Throwing stops the game,
    /// with a crash report.
    /// </remarks>
    /// <param name="canvas">What to draw on. Valid during the call only.</param>
    /// <param name="ship">The ship that the display is in.</param>
    void Draw(DisplayCanvas canvas, in ShipInstruments ship);
}
