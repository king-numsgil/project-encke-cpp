using Encke.ModHost;

namespace Encke.Tests;

public class SemVersionTests
{
    private static SemVersion Version(string text)
    {
        Assert.True(SemVersion.TryParse(text, out SemVersion version), text);
        return version;
    }

    [Theory]
    [InlineData("1")]
    [InlineData("1.0")]
    [InlineData("1.0.0.0")]
    [InlineData("1.0.0-beta")]
    [InlineData("1.0.-1")]
    [InlineData("1.0. 0")]
    [InlineData("01.0.0")]
    [InlineData("65535.0.0")]
    [InlineData("")]
    [InlineData(null)]
    public void OnlyThreeNumbersAreAVersion(string? text) => Assert.False(SemVersion.TryParse(text, out _));

    [Theory]
    [InlineData("1.2.3", "1.2.3", true)]
    [InlineData("1.3.0", "1.2.3", true)]
    [InlineData("1.2.2", "1.2.3", false)]
    [InlineData("2.0.0", "1.2.3", false)]
    [InlineData("1.9.0", "2.0.0", false)]
    // Before 1.0 a new minor may break things.
    [InlineData("0.2.6", "0.2.3", true)]
    [InlineData("0.2.3", "0.2.6", false)]
    [InlineData("0.3.1", "0.2.3", false)]
    [InlineData("1.0.0", "0.9.0", false)]
    public void NewerWillDoUntilItBreaksThings(string provided, string required, bool expected) =>
        Assert.Equal(expected, Version(provided).Satisfies(Version(required)));

    [Fact]
    public void NumbersCompareAsNumbers() => Assert.True(Version("1.10.0").Satisfies(Version("1.9.0")));
}
