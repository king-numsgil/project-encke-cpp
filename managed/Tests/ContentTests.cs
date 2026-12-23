using System.Text.Json.Nodes;
using Encke.ModHost;

namespace Encke.Tests;

/// <summary>Mods' files, by name, and the patches to them.</summary>
public sealed class ContentTests : IDisposable
{
    private sealed record Drive(double DriveG, Vec3 At, OrderedDictionary<string, int> Tanks, List<string> Notes);

    private const string Original = """
        {
            // A comment.
            "drive_g": 3.0, "at": [1, 2.5, -3], "tanks": { "b": 2, "a": 1 }, "notes": ["one", "two"]
        }
        """;

    private readonly string _root = Directory.CreateTempSubdirectory("encke-test-").FullName;
    private readonly List<string> _problems = [];

    public void Dispose() => Directory.Delete(_root, recursive: true);

    private void Put(string file, string text)
    {
        string path = Path.Combine(_root, file);
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, text);
    }

    private FoundMod Mod(string id, params string[] dependencies)
    {
        Directory.CreateDirectory(Path.Combine(_root, id));
        SemVersion version = SemVersion.From(new Version(1, 0, 0));
        return new FoundMod(Path.Combine(_root, id),
            new ModManifest(id, id, version, version, null, dependencies.ToDictionary(d => d, _ => version)), null);
    }

    private Drive Read(ContentFiles files, string by = "base", string name = "base:modules/drive.json") => files.Read<Drive>(by, name);

    private static string Patch(string changes, string target = "base:modules/drive.json") =>
        $$"""{ "target": "{{target}}", "changes": [{{changes}}] }""";

    [Fact]
    public void FilesGoByTheirModsIdOrWithoutToTheirOwn()
    {
        Put("base/modules/drive.json", Original);
        ContentFiles files = ContentPatches.Apply([Mod("base"), Mod("tug", "base")], _problems);
        Assert.Empty(_problems);

        Drive drive = Read(files, "base", "modules/drive.json");
        Assert.Equal((3.0, new Vec3(1, 2.5, -3)), (drive.DriveG, drive.At));
        // In the file's order, whatever the names hash to.
        Assert.Equal(["b", "a"], drive.Tanks.Keys);
        Assert.Equal(3.0, Read(files, "tug").DriveG);
        Assert.Equal(Path.Combine(_root, "base", "modules", "drive.json"), files.PathOf("tug", "base:modules/drive.json"));

        Assert.Contains("tug: modules/drive.json", Assert.Throws<InvalidDataException>(() => Read(files, "tug", "modules/drive.json")).Message);
        Assert.Contains("no mod \"tag\"", Assert.Throws<InvalidDataException>(() => Read(files, "tug", "tag:x.json")).Message);
        foreach (string outside in new[] { "../base/mod.json", "base:../x.json", "base:C:/x.json", "a\\b.json", "/x.json", "" })
        {
            Assert.Contains("not a file's name", Assert.Throws<InvalidDataException>(() => files.PathOf("tug", outside)).Message);
        }
    }

    [Fact]
    public void PatchesApplyInLoadOrderAndLeaveTheFileAlone()
    {
        Put("base/modules/drive.json", Original);
        Put("tug/patches/b.json", Patch("""{ "op": "replace", "path": "/drive_g", "value": 5 }"""));
        Put("tug/patches/a.json", Patch("""
            { "op": "replace", "path": "/drive_g", "value": 4 },
            { "op": "add", "path": "/tanks/c", "value": 3 },
            { "op": "remove", "path": "/tanks/b" },
            { "op": "add", "path": "/notes/-", "value": "last" },
            { "op": "add", "path": "/notes/0", "value": "first" }
            """));
        Put("zoom/patches/more/faster.json", Patch("""{ "op": "replace", "path": "/drive_g", "value": 6 }, { "op": "remove", "path": "/notes/1" }"""));

        Drive one = Read(ContentPatches.Apply([Mod("base"), Mod("tug", "base")], _problems));
        Assert.Equal(5.0, one.DriveG);
        Assert.Equal(["a", "c"], one.Tanks.Keys);
        Assert.Equal(["first", "one", "two", "last"], one.Notes);

        Drive both = Read(ContentPatches.Apply([Mod("base"), Mod("tug", "base"), Mod("zoom", "base")], _problems));
        Assert.Equal(6.0, both.DriveG);
        Assert.Equal(["first", "two", "last"], both.Notes);
        Assert.Empty(_problems);
        Assert.Equal(Original, File.ReadAllText(Path.Combine(_root, "base/modules/drive.json")));
    }

    [Theory]
    [InlineData("""{ "op": "replace", "path": "/warp", "value": 1 }""", "change 1, replace /warp in base:modules/drive.json: there is no \"warp\"")]
    [InlineData("""{ "op": "remove", "path": "/tanks/z" }""", "there is no \"z\" to remove")]
    [InlineData("""{ "op": "add", "path": "/pumps/a", "value": 1 }""", "there is nothing at /pumps")]
    [InlineData("""{ "op": "add", "path": "/drive_g/a", "value": 1 }""", "single value")]
    [InlineData("""{ "op": "replace", "path": "/notes/2", "value": "x" }""", "no place in a list of 2")]
    [InlineData("""{ "op": "add", "path": "drive_g", "value": 1 }""", "starts with /")]
    [InlineData("""{ "op": "test", "path": "/drive_g", "value": 1 }""", "\"test\", not add, replace or remove")]
    [InlineData("""{ "op": "add", "path": "/drive_g" }""", "no \"value\"")]
    [InlineData("""{ "op": "remove", "path": "/drive_g", "value": 1 }""", "takes no \"value\"")]
    [InlineData("""{ "op": "remove", "path": "/drive_g", "why": 1 }""", "\"why\"")]
    [InlineData("", "at least one")]
    public void APatchThatDoesNotFitIsNamed(string change, string complaint)
    {
        Put("base/modules/drive.json", Original);
        Put("tug/patches/bad.json", Patch(change));
        ContentPatches.Apply([Mod("base"), Mod("tug", "base")], _problems);
        string problem = Assert.Single(_problems);
        Assert.StartsWith("tug: patches/bad.json: ", problem);
        Assert.Contains(complaint, problem);
    }

    [Fact]
    public void EveryPatchThatIsWrongIsToldOfAtOnce()
    {
        Put("base/modules/drive.json", Original);
        const string Fine = """{ "op": "remove", "path": "/drive_g" }""";
        Put("tug/patches/a.json", "{ nonsense");
        Put("tug/patches/b.json", Patch(Fine, "base:nowhere.json"));
        Put("tug/patches/c.json", Patch(Fine, "horn:config.json"));
        Put("tug/patches/d.json", Patch(Fine, "tug:config.json"));
        Put("tug/patches/e.json", Patch(Fine, "gone:config.json"));
        ContentPatches.Apply([Mod("base"), Mod("horn"), Mod("tug", "base")], _problems);
        Assert.Equal(5, _problems.Count);
        Assert.StartsWith("tug: patches/a.json: ", _problems[0]);
        Assert.Contains("base: nowhere.json", _problems[1]);
        Assert.Contains("mod.json must have horn", _problems[2]);
        Assert.Contains("the mod's own", _problems[3]);
        Assert.Contains("no mod \"gone\"", _problems[4]);
    }

    [Fact]
    public void AFileThatPatchesBrokeSaysWhose()
    {
        Put("base/modules/drive.json", Original);
        Put("tug/patches/a.json", Patch("""{ "op": "replace", "path": "/drive_g", "value": "fast" }"""));
        ContentFiles files = ContentPatches.Apply([Mod("base"), Mod("tug", "base")], _problems);
        Assert.Empty(_problems);
        Assert.Contains("base: modules/drive.json, as patched by tug: ", Assert.Throws<InvalidDataException>(() => Read(files)).Message);
    }

    [Fact]
    public void PathsEscapeTheirTwoSpecialCharacters()
    {
        JsonNode json = JsonNode.Parse("""{ "a/b": { "~1": 1 } }""")!;
        new JsonChange(JsonOperation.Replace, "/a~1b/~01", 2).Apply(json);
        Assert.Equal("""{"a/b":{"~1":2}}""", json.ToJsonString());
    }
}
