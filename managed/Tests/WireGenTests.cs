using Encke.Wire;
using Encke.WireGen;

namespace Encke.Tests;

public class WireGenTests
{
    private const string Sample = """
        {
            "enums": [
                { "name": "Mode", "doc": "A mode.", "type": "u8", "values": [ { "name": "slow_down", "value": 1, "doc": "Slower." } ] }
            ],
            "structs": [
                {
                    "name": "Mixed",
                    "doc": "Holes & all.",
                    "fields": [
                        { "name": "on", "type": "bool", "doc": "At 0." },
                        { "name": "speed", "type": "f64", "doc": "At 8." },
                        { "name": "mode", "type": "Mode", "doc": "At 16." },
                        { "name": "count", "type": "i32", "doc": "At 20." },
                        { "name": "small", "type": "u16", "doc": "At 24, and the size is 32." }
                    ]
                }
            ],
            "tables": [
                {
                    "name": "Calls",
                    "doc": "Some calls.",
                    "functions": [
                        {
                            "name": "take_it", "doc": "Takes it.", "returns": "bool",
                            "parameters": [ { "name": "mixed", "type": "Mixed const*" }, { "name": "mode", "type": "Mode" } ]
                        }
                    ]
                }
            ]
        }
        """;

    private static string Complaint(string from, string to)
    {
        string json = Sample.Replace(from, to);
        Assert.NotEqual(Sample, json);
        return Assert.Throws<WireException>(() => WireDescription.Parse(json)).Message;
    }

    [Fact]
    public void FieldsLieWhereCPutsThem()
    {
        WireDescription description = WireDescription.Parse(Sample);
        (IReadOnlyList<int> offsets, int size) = description.Layout(description.Structs[0]);

        Assert.Equal([0, 8, 16, 20, 24], offsets);
        Assert.Equal(32, size);
    }

    [Fact]
    public void BothSidesSaySameThing()
    {
        WireDescription description = WireDescription.Parse(Sample);
        string cpp = CppWriter.Write(description);
        string csharp = CSharpWriter.Write(description);

        Assert.Contains("bool (*take_it)(Mixed const* mixed, Mode mode) noexcept;", cpp);
        Assert.Contains("SlowDown = 1,", cpp);
        Assert.Contains("static_assert(offsetof(Mixed, speed) == 8);", cpp);
        Assert.Contains("public delegate* unmanaged<Mixed*, Mode, bool> TakeIt;", csharp);
        Assert.Contains("/// Holes &amp; all.", csharp);
        Assert.Contains($"0x{description.Version():x16}", cpp);
        Assert.Contains($"0x{description.Version():x16}", csharp);
    }

    [Fact]
    public void TheVersionFollowsTheBoundaryAndNotItsComments()
    {
        ulong version = WireDescription.Parse(Sample).Version();

        Assert.Equal(version, WireDescription.Parse(Sample.Replace("Slower.", "Not as fast.")).Version());
        Assert.NotEqual(version, WireDescription.Parse(Sample.Replace("\"value\": 1", "\"value\": 2")).Version());
        Assert.NotEqual(version, WireDescription.Parse(Sample.Replace("\"u16\"", "\"i16\"")).Version());
        Assert.NotEqual(version, WireDescription.Parse(Sample.Replace("\"speed\"", "\"velocity\"")).Version());
    }

    [Theory]
    [InlineData("\"Mixed const*\"", "\"Mixed\"", "cannot cross by value")]
    [InlineData("\"Mixed const*\"", "\"Mixed**\"", "pointer to a pointer")]
    [InlineData("\"Mixed const*\"", "\"Mixde*\"", "no type \"Mixde\"")]
    [InlineData("\"type\": \"u8\"", "\"type\": \"f32\"", "stored as an integer")]
    [InlineData("\"name\": \"speed\"", "\"name\": \"on\"", "there twice")]
    [InlineData("\"name\": \"speed\"", "\"name\": \"Speed\"", "like_this")]
    [InlineData("\"name\": \"Calls\"", "\"name\": \"Mixed\"", "defined twice")]
    [InlineData("\"doc\": \"Takes it.\"", "\"doc\": \"\"", "wants a \"doc\"")]
    [InlineData("\"doc\": \"Takes it.\"", "\"docs\": \"Takes it.\"", "docs")]
    public void AMistakeIsNamed(string from, string to, string expected) => Assert.Contains(expected, Complaint(from, to));

    [Fact]
    public void TheRealBoundaryIsLaidOutAsTheEngineHasIt() => Assert.Empty(WireLayout.Check());
}
