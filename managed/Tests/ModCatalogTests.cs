using Encke.ModHost;

namespace Encke.Tests;

public class ModCatalogTests
{
    private static readonly SemVersion s_api = new(0, 1, 2);

    private static SemVersion Version(string text)
    {
        Assert.True(SemVersion.TryParse(text, out SemVersion version), text);
        return version;
    }

    private static Dictionary<string, SemVersion> Versions(string[] pairs) =>
        pairs.Select(p => p.Split(' ')).ToDictionary(p => p[0], p => Version(p[1]));

    // Dependencies and references as "name 1.0.0". A mod's assembly is named
    // as it is, in capitals.
    private static FoundMod Mod(string id, string[] dependencies, string[]? references = null, string version = "1.0.0", string encke = "0.1.0", string? assemblyVersion = null, string? assembly = null)
    {
        var manifest = new ModManifest(id, id, Version(version), Version(encke), $"{id}.dll", Versions(dependencies));
        var facts = new AssemblyFacts(assembly ?? id.ToUpperInvariant(), Version(assemblyVersion ?? version), Versions(references ?? []));
        return new FoundMod(id, manifest, facts);
    }

    private static List<string> ProblemsIn(params FoundMod[] mods)
    {
        var problems = new List<string>();
        ModCatalog.Order(mods, s_api, new HashSet<string>(), problems);
        return problems;
    }

    private static string OnlyProblemIn(params FoundMod[] mods) => Assert.Single(ProblemsIn(mods));

    [Fact]
    public void DependenciesComeFirstAndTheRestGoById()
    {
        FoundMod[] mods =
        [
            Mod("zebra", []),
            Mod("apple", ["zebra 1.0.0", "mango 1.0.0"]),
            Mod("mango", ["zebra 1.0.0"]),
            Mod("berry", []),
        ];
        var problems = new List<string>();
        string[] expected = ["zebra", "mango", "apple", "berry"];

        Assert.Equal(expected, ModCatalog.Order(mods, s_api, new HashSet<string>(), problems).Select(m => m.Id));
        // However the disk happened to list them.
        Assert.Equal(expected, ModCatalog.Order([.. mods.Reverse()], s_api, new HashSet<string>(), problems).Select(m => m.Id));
        Assert.Empty(problems);
    }

    [Fact]
    public void ACircleIsShownOnceWithoutWhatOnlyLeadsToIt() =>
        Assert.Equal("these mods depend on each other in a circle: b -> c -> d -> b",
            OnlyProblemIn(Mod("a", ["b 1.0.0"]), Mod("b", ["c 1.0.0"]), Mod("c", ["d 1.0.0"]), Mod("d", ["b 1.0.0"])));

    [Fact]
    public void AMissingModIsNamedWithWhoWantsIt() =>
        Assert.Equal("a wants b 1.0.0, which is not installed", OnlyProblemIn(Mod("a", ["b 1.0.0"])));

    [Fact]
    public void ABrokenModIsNotCalledMissing()
    {
        var problems = new List<string>();
        ModCatalog.Order([Mod("a", ["b 1.0.0"])], s_api, new HashSet<string> { "b" }, problems);
        Assert.Empty(problems);
    }

    [Fact]
    public void AnOlderModThanWantedIsRefused() =>
        Assert.Equal("a wants b 1.1.0, and 1.0.0 is installed", OnlyProblemIn(Mod("a", ["b 1.1.0"]), Mod("b", [])));

    [Theory]
    [InlineData("0.1.0", 0)]
    [InlineData("0.1.2", 0)]
    [InlineData("0.1.3", 1)]
    [InlineData("0.2.0", 1)]
    [InlineData("1.0.0", 1)]
    public void TheApiMustBeNewEnough(string encke, int expected) =>
        Assert.Equal(expected, ProblemsIn(Mod("a", [], encke: encke)).Count);

    [Fact]
    public void TheDllMustBeTheVersionTheFileSays() =>
        Assert.Contains("a.dll is version 1.0.1, and its mod.json says 1.0.0", OnlyProblemIn(Mod("a", [], assemblyVersion: "1.0.1")));

    [Fact]
    public void WhatTheDllUsesMustBeDeclared() =>
        Assert.Equal("a uses B, so its mod.json must have b in \"dependencies\"",
            OnlyProblemIn(Mod("a", [], ["B 1.0.0"]), Mod("b", [])));

    [Fact]
    public void AFileCannotClaimToWorkWithOlderThanItWasCompiledAgainst()
    {
        Assert.Equal("a was compiled against b 1.2.0, and its mod.json says 1.1.0",
            OnlyProblemIn(Mod("a", ["b 1.1.0"], ["B 1.2.0"]), Mod("b", [], version: "1.2.0")));
        Assert.Equal("a was compiled against encke 0.1.2, and its mod.json says 0.1.0",
            OnlyProblemIn(Mod("a", [], ["Encke.Api 0.1.2"])));
    }

    [Fact]
    public void WhatIsNeitherOursNorAModsIsTheModsOwnBusiness() =>
        Assert.Empty(ProblemsIn(Mod("a", [], ["System.Runtime 10.0.0", "Newtonsoft.Json 13.0.0"])));

    [Fact]
    public void AssemblyNamesAreTakenOnce()
    {
        Assert.Equal("b and a both have an assembly named SAME", OnlyProblemIn(Mod("a", [], assembly: "SAME"), Mod("b", [], assembly: "SAME")));
        Assert.Contains("cannot be named Encke.Api", OnlyProblemIn(Mod("a", [], assembly: "Encke.Api")));
        Assert.Contains("not for mods", OnlyProblemIn(Mod("a", [], ["ModHost 1.0.0"])));
    }

    [Fact]
    public void ARealDllIsRead()
    {
        AssemblyFacts facts = AssemblyFacts.Read(typeof(LoadedMods).Assembly.Location);

        Assert.Equal("ModHost", facts.Name);
        Assert.Equal(SemVersion.From(typeof(IMod).Assembly.GetName().Version!), facts.References["Encke.Api"]);
    }

    [Fact]
    public void FoldersThatAreNotModsAreToldAllAtOnce()
    {
        DirectoryInfo root = Directory.CreateTempSubdirectory("encke-mods-");
        try
        {
            root.CreateSubdirectory("empty");
            DirectoryInfo fake = root.CreateSubdirectory("fake");
            File.WriteAllText(Path.Combine(fake.FullName, "mod.json"),
                """{ "id": "fake", "name": "Fake", "version": "1.0.0", "encke": "0.1.0", "assembly": "Fake.dll" }""");
            File.WriteAllText(Path.Combine(fake.FullName, "Fake.dll"), "not a DLL");

            var broken = new HashSet<string>();
            var problems = new List<string>();
            Assert.Empty(ModCatalog.Scan(root.FullName, broken, problems));

            Assert.Equal(["empty", "fake"], broken.Order());
            Assert.Equal(2, problems.Count);
            Assert.StartsWith("empty: cannot read mod.json", problems[0]);
            Assert.StartsWith("fake: cannot read Fake.dll", problems[1]);
        }
        finally
        {
            root.Delete(recursive: true);
        }
    }
}
