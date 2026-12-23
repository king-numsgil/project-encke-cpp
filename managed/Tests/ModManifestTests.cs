using Encke.ModHost;

namespace Encke.Tests;

public class ModManifestTests
{
    private const string Good = """
        {
            // Comments are allowed.
            "id": "cargo_plus",
            "name": "Cargo Plus",
            "version": "1.2.3",
            "encke": "0.1.0",
            "assembly": "CargoPlus.dll",
            "dependencies": { "base": "0.1.0" }
        }
        """;

    private static List<string> ProblemsIn(string json, string folder = "cargo_plus")
    {
        var problems = new List<string>();
        Assert.Null(ModManifest.Parse(json, folder, problems));
        Assert.NotEmpty(problems);
        return problems;
    }

    [Fact]
    public void AGoodFileIsRead()
    {
        var problems = new List<string>();
        ModManifest? manifest = ModManifest.Parse(Good, "cargo_plus", problems);

        Assert.Empty(problems);
        Assert.NotNull(manifest);
        Assert.Equal("cargo_plus", manifest.Id);
        Assert.Equal("Cargo Plus", manifest.Name);
        Assert.Equal(new SemVersion(1, 2, 3), manifest.Version);
        Assert.Equal(new SemVersion(0, 1, 0), manifest.Encke);
        Assert.Equal("CargoPlus.dll", manifest.Assembly);
        Assert.Equal(new SemVersion(0, 1, 0), manifest.Dependencies["base"]);
    }

    [Fact]
    public void AModWithoutCodeNeedsNoAssembly()
    {
        var problems = new List<string>();
        ModManifest? manifest = ModManifest.Parse(
            """{ "id": "paint", "name": "Paint", "version": "1.0.0", "encke": "0.1.0" }""", "paint", problems);

        Assert.Empty(problems);
        Assert.Null(manifest!.Assembly);
        Assert.Empty(manifest.Dependencies);
    }

    [Theory]
    [InlineData("\"cargo_plus\"", "\"Cargo\"", "\"id\" is \"Cargo\"")]
    [InlineData("\"cargo_plus\"", "\"encke\"", "the engine's")]
    [InlineData("\"cargo_plus\"", "\"cargo\"", "they must match")]
    [InlineData("\"Cargo Plus\"", "\" \"", "\"name\" is empty")]
    [InlineData("\"1.2.3\"", "\"1.2\"", "\"version\" is \"1.2\"")]
    [InlineData("\"CargoPlus.dll\"", "\"../CargoPlus.dll\"", "\"assembly\"")]
    [InlineData("\"CargoPlus.dll\"", "\"CargoPlus\"", "\"assembly\"")]
    [InlineData("\"base\"", "\"cargo_plus\"", "depends on itself")]
    [InlineData("\"name\"", "\"nmae\"", "nmae")]
    [InlineData("\"Cargo Plus\"", "null", "name")]
    [InlineData("\"name\": \"Cargo Plus\",", "", "name")]
    [InlineData("\"name\": \"Cargo Plus\",", "\"name\": \"a\", \"name\": \"b\",", "name")]
    public void AMistakeIsNamed(string from, string to, string expected)
    {
        string json = Good.Replace(from, to);
        Assert.NotEqual(Good, json);
        Assert.Contains(ProblemsIn(json), p => p.Contains(expected));
    }

    [Fact]
    public void EveryMistakeIsToldAtOnce() =>
        Assert.Equal(3, ProblemsIn(Good.Replace("1.2.3", "x").Replace("0.1.0", "y")).Count);

    [Fact]
    public void WhatIsNotJsonSaysWhere() =>
        Assert.Contains(ProblemsIn("{ \"id\": "), p => p.Contains("LineNumber"));
}
