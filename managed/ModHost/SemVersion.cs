using System.Diagnostics.CodeAnalysis;
using System.Globalization;

namespace Encke.ModHost;

/// <summary>major.minor.patch, by semver's rules. No pre-release tags: an assembly's version cannot hold one.</summary>
internal readonly record struct SemVersion(int Major, int Minor, int Patch) : IComparable<SemVersion>
{
    // Assembly versions keep each number in 16 bits, the last value reserved.
    private const int Largest = 65534;

    /// <summary>The first three numbers of an assembly's version.</summary>
    public static SemVersion From(Version version) =>
        new(version.Major, version.Minor, Math.Max(version.Build, 0));

    /// <summary>Reads exactly three numbers, or fails.</summary>
    public static bool TryParse([NotNullWhen(true)] string? text, out SemVersion version)
    {
        version = default;
        string[] parts = text?.Split('.') ?? [];
        Span<int> numbers = stackalloc int[3];
        if (parts.Length != 3)
        {
            return false;
        }
        for (int i = 0; i < 3; ++i)
        {
            bool padded = parts[i].Length > 1 && parts[i][0] == '0';
            if (padded || !int.TryParse(parts[i], NumberStyles.None, CultureInfo.InvariantCulture, out numbers[i]) || numbers[i] > Largest)
            {
                return false;
            }
        }
        version = new SemVersion(numbers[0], numbers[1], numbers[2]);
        return true;
    }

    /// <summary>
    /// Whether this version will do for something made for
    /// <paramref name="required"/>: the same or newer, with nothing broken in
    /// between. That means the same major, and while it is 0 the same minor.
    /// </summary>
    public bool Satisfies(SemVersion required) =>
        Major == required.Major && (Major != 0 || Minor == required.Minor) && CompareTo(required) >= 0;

    /// <inheritdoc/>
    public int CompareTo(SemVersion other) =>
        (Major, Minor, Patch).CompareTo((other.Major, other.Minor, other.Patch));

    /// <summary>As the <see cref="Version"/> mods see.</summary>
    public Version ToVersion() => new(Major, Minor, Patch);

    /// <inheritdoc/>
    public override string ToString() => $"{Major}.{Minor}.{Patch}";
}
