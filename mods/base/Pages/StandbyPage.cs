namespace Encke.Base.Pages;

/// <summary>What a display shows with nothing better to do.</summary>
internal sealed class StandbyPage : IDisplayPage
{
    /// <inheritdoc/>
    public void Draw(DisplayCanvas canvas, in ShipInstruments ship)
    {
        canvas.Clear(Style.Back);
        canvas.Text(canvas.Width / 2, (canvas.Height - Style.TitleHeight) / 2, "STANDBY", Style.TitleHeight, Style.Dim, TextAlign.Centre);
    }
}
