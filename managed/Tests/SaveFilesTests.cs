using Encke.ModHost;

namespace Encke.Tests;

/// <summary>The folder of universes.</summary>
public sealed class SaveFilesTests : IDisposable
{
    private readonly string _root = Directory.CreateTempSubdirectory("encke-test-").FullName;
    private readonly SaveFiles _saves;

    // Not there yet, as on a first start.
    public SaveFilesTests() => _saves = new SaveFiles(Path.Combine(_root, "saves"));

    public void Dispose() => Directory.Delete(_root, recursive: true);

    private static FoundMod Mod(string id, string version)
    {
        Assert.True(SemVersion.TryParse(version, out SemVersion parsed));
        return new FoundMod(id, new ModManifest(id, id, parsed, parsed, null, new Dictionary<string, SemVersion>()), null);
    }

    private static readonly FoundMod[] s_mods = [Mod("base", "0.1.0"), Mod("horn", "1.2.0")];

    private static SaveDocument Save(ulong step, string name = "Été", int minute = 0) => new(
        SaveJson.Format, name, new DateTime(2026, 12, 30, 12, minute, 0, DateTimeKind.Utc), "space", step, 0,
        s_mods.ToDictionary(m => m.Id, m => m.Manifest.Version.ToString()), 0, [], []);

    private string PathOf(string folder, string file) => Path.Combine(_root, "saves", folder, file);

    [Fact]
    public void TheLastThreeBeforeAreKept()
    {
        Assert.Empty(_saves.List(s_mods));
        for (ulong step = 1; step <= 6; ++step)
        {
            _saves.Write("a", Save(step, minute: (int)step));
        }
        Assert.Equal([6ul, 5ul, 4ul, 3ul], Enumerable.Range(0, 4).Select(older => _saves.Read("a", older, s_mods).Step));
        Assert.Throws<InvalidDataException>(() => _saves.Read("a", 4, s_mods));
        Assert.Equal(4, Directory.GetFiles(Path.Combine(_root, "saves", "a")).Length);

        // The last saved first, each with its own behind it.
        _saves.Write("b", Save(1, "Other", minute: 30));
        Assert.Equal([("b", 0, "Other"), ("a", 0, "Été"), ("a", 1, "Été"), ("a", 2, "Été"), ("a", 3, "Été")],
            _saves.List(s_mods).Select(s => (s.Folder, s.Older, s.Name)));
        Assert.All(_saves.List(s_mods), s => Assert.Null(s.Problem ?? s.Note));
    }

    [Theory]
    [InlineData("")]
    [InlineData("{ \"format\": 1, \"na")]
    [InlineData("[]")]
    [InlineData("{ \"format\": 1 }")]
    [InlineData("{ \"format\": 0 }")]
    [InlineData("{ \"format\": 1, \"format\": 1 }")]
    public void ABrokenFileIsToldAndTheOneBeforeStillLoads(string text)
    {
        _saves.Write("a", Save(1));
        _saves.Write("a", Save(2));
        File.WriteAllText(PathOf("a", "universe.json"), text);
        List<SaveSummary> list = _saves.List(s_mods);
        Assert.Equal(("a", true), (list[0].Name, list[0].Problem is not null));
        Assert.Null(list[1].Problem);
        Assert.Throws<InvalidDataException>(() => _saves.Read("a", 0, s_mods));
        Assert.Equal(1ul, _saves.Read("a", 1, s_mods).Step);
    }

    [Fact]
    public void OneFromANewerEnckeSaysSo()
    {
        _saves.Write("a", Save(1) with { Format = SaveJson.Format + 1 });
        Assert.Contains("a newer Encke", _saves.List(s_mods)[0].Problem);
    }

    [Fact]
    public void AMissingModIsRefusedByNameAndAnotherVersionIsOnlyNoted()
    {
        _saves.Write("a", Save(1));
        byte[] before = File.ReadAllBytes(PathOf("a", "universe.json"));
        FoundMod[] without = [Mod("base", "0.2.0")];
        SaveSummary save = Assert.Single(_saves.List(without));
        Assert.Contains("horn 1.2.0", save.Problem);
        Assert.Contains("base was 0.1.0 and is 0.2.0", save.Note);
        Assert.Contains("horn 1.2.0", Assert.Throws<InvalidDataException>(() => _saves.Read("a", 0, without)).Message);
        Assert.Equal(before, File.ReadAllBytes(PathOf("a", "universe.json")));

        // One more mod than there was is nothing to speak of.
        save = Assert.Single(_saves.List([.. s_mods, Mod("new", "1.0.0")]));
        Assert.Null(save.Problem ?? save.Note);
    }

    [Fact]
    public void SavesThatFailLeaveAllThatCameBefore()
    {
        for (ulong step = 1; step <= 4; ++step)
        {
            _saves.Write("a", Save(step));
        }
        ulong[] Steps() => [.. Enumerable.Range(0, 4).Select(older => _saves.Read("a", older, s_mods).Step)];
        using (File.Open(PathOf("a", "universe.json"), FileMode.Open, FileAccess.Read, FileShare.Read))
        {
            for (int again = 0; again < 4; ++again)
            {
                Assert.ThrowsAny<Exception>(() => _saves.Write("a", Save(9)));
            }
            Assert.Equal([4ul, 3ul, 2ul, 1ul], Steps());
        }
        _saves.Write("a", Save(5));
        Assert.Equal([5ul, 4ul, 3ul, 2ul], Steps());
    }

    [Theory]
    [InlineData("Ma première", "Ma première")]
    [InlineData("a/b\\c:d", "a_b_c_d")]
    [InlineData("  .. ", null)]
    [InlineData("", null)]
    [InlineData("dots...", "dots")]
    [InlineData("con", "_con")]
    [InlineData("LPT1.old", "_LPT1.old")]
    public void AnyNameGetsAFolder(string name, string? folder)
    {
        Assert.Equal(folder, _saves.NewFolder(name));
        if (folder is not null)
        {
            _saves.Write(folder, Save(1, name));
            Assert.Equal(name, Assert.Single(_saves.List(s_mods)).Name);
            Assert.Equal($"{folder} 2", _saves.NewFolder(name));
        }
    }

    [Fact]
    public void DeletingTakesTheUniverseAndNothingElse()
    {
        _saves.Write("a", Save(1));
        _saves.Write("a", Save(2));
        _saves.Write("b", Save(1));
        File.WriteAllText(PathOf("b", "notes.txt"), "mine");
        _saves.Delete("a");
        _saves.Delete("b");
        Assert.Empty(_saves.List(s_mods));
        Assert.False(Directory.Exists(Path.Combine(_root, "saves", "a")));
        Assert.True(File.Exists(PathOf("b", "notes.txt")));
        Assert.Throws<IOException>(() => _saves.Delete(".."));
        Assert.Throws<IOException>(() => _saves.Delete("a/../b"));
    }
}
