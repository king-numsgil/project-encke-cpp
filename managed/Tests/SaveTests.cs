using System.Text.Json;
using System.Text.Json.Nodes;
using Encke.Base.Drive;

namespace Encke.Tests;

/// <summary>The Vera Rubin's systems, saved and loaded in the middle of things.</summary>
public sealed class ShipSaveTests : VeraRubinTests
{
    // Does the same to her and to one like her that is never saved. After each part she is
    // loaded, a few steps into it so that it falls between two ticks, and the two go on alike.
    private void SavedAfterEach(params Action<ShipSaveTests>[] parts)
    {
        var other = new ShipSaveTests();
        for (int i = 0; i < parts.Length; ++i)
        {
            parts[i](this);
            parts[i](other);
            Steps(i % 6);
            other.Steps(i % 6);
            Reload();
            Assert.Equal(other.Readings(), Readings());
            Run(1);
            other.Run(1);
            Assert.Equal(other.Readings(), Readings());
            Assert.Equal(other.Drive, Drive);
        }
        // What does not show yet would by then.
        Run(120);
        other.Run(120);
        Assert.Equal(other.Readings(), Readings());
    }

    [Fact]
    public void AStartGoesOnFromWhereverItWasSaved() => SavedAfterEach(
        _ => { },
        s => s.Press("battery", "ON"),
        s => s.Press("bank_1", "COOL"),
        s => s.Run(13),
        // One that is ready, and one that is not, which trips.
        s => { s.Press("bank_1", "A"); s.Press("bank_2", "B"); },
        s => { s.Press("loop_1", "HEAT"); s.Press("pump_1", "ON"); },
        s => s.Press("power_reset", "RESET"),
        s => { s.Press("bank_2", "COOL"); s.Press("bank_3", "COOL"); s.Run(20); },
        s => { s.Press("bank_2", "A"); s.Press("bank_3", "A"); s.Press("torch_power", "A"); },
        s => { s.Press("cooling_reset", "RESET"); s.Run(15); s.Press("pump_1", "ON"); s.Press("nozzle_field", "ON"); s.Press("drivers", "WARM"); },
        s => { s.Run(4); s.Press("pellet_feed", "ON"); s.Press("ignite", "ON"); s.Press("tap", "ON"); });

    [Fact]
    public void CandlesStayLitAndHotOnesHot()
    {
        SavedAfterEach(
            s => s.StartPower(),
            s => { s.Press("candle_power", "B"); s.Press("candle_field", "ON"); s.Press("candle_doors", "OPEN"); s.Press("candle_neon", "AUTO"); },
            s => { s.Run(6); s.Press("candle_a", "HEAT"); s.Press("candle_c", "HEAT"); s.Run(4); },
            s => { s.Run(8); s.Press("candle_b", "HEAT"); },
            s => { s.Press("candle_a", "LIGHT"); s.Press("candle_c", "LIGHT"); s.Press("engine_lever", "CANDLES"); s.Lever(0.7); s.Run(1); },
            s => s.Press("candle_c", "HEAT"));
        Assert.Equal((int)CandleStage.Lit, Read(CandleNames.Stage[0]));
        Assert.True(Drive.Acceleration > 0);
        Assert.True(Read("tank_neon") < 293000);
    }

    [Fact]
    public void TheTorchIsLoadedOutAndTheLeverHasToComeBackFirst()
    {
        StartPower();
        StartLoops(1, 2, 3, 4);
        ArmTorch();
        Lever(1);
        Run(5);
        Assert.Equal((1, true), (Read("torch_lit"), Drive.Acceleration > 9));
        double neon = Read("tank_neon");

        // Still held forward, it lights nothing.
        Reload();
        Run(2);
        Assert.Equal((0, 0, TorchHold.Lever), (Read("torch_lit"), Drive.Acceleration, (TorchHold)(int)Read("torch_hold")));
        Assert.InRange(Read("tank_neon"), neon - 50, neon);

        Lever(0);
        Run(0.1);
        Lever(1);
        Run(1);
        Assert.Equal((1, true), (Read("torch_lit"), Drive.Acceleration > 9));
    }

    [Fact]
    public void WhatTheGameNoLongerHasIsLeftOutAndWhatIsNewStartsAnew()
    {
        StartPower();
        double charge = Read("bank_1_charge");
        Reload(text => text
            .Replace("\"avionics_1\": \"OFF\"", "\"avionics_1\": \"C\"")
            .Replace("\"bank_4\": \"B\"", "\"bank_5\": \"B\"")
            .Replace("\"cells_spent\"", "\"cells_worn\"")
            .Replace("\"pumps_tripped\"", "\"pumps_broken\""));
        Assert.Equal(("OFF", "OFF", "A", charge), (Position("avionics_1"), Position("bank_4"), Position("bank_1"), Read("bank_1_charge")));
        Run(10);
        Assert.Equal(5.0e9, Read("bank_capacity"));
        Assert.InRange(Read("bank_1_charge"), charge - 1e8, charge);
    }
}

/// <summary>What mods write in a save and read back, without a game.</summary>
public class SaveJsonTests
{
    private enum Mood
    {
        Calm,
        VeryAngry,
    }

    private sealed record Part(double Size, bool Fine);

    private sealed record Everything(double Exact, Mood Mood, string Text, [FixedCount] Part[] Parts, Dictionary<string, int> Counts, Vec3 Place, Quat Turn, Part? Maybe);

    private static readonly Everything s_start = new(1, Mood.Calm, "", [new Part(1, true), new Part(2, true)], [], default, Quat.Identity, null);

    private static SaveDocument Empty() => new(
        SaveJson.Format, "test", DateTime.UtcNow, "space", 0, 0, [], 3,
        [new ShipDocument(3, "base", 0, true, null, default, Quat.Identity, default, default, [], [], [], [], [])], []);

    private static SavedGame For(string mod, SaveDocument document) => new(mod, new ModLog(mod), document);

    private static T ReadFrom<T>(string json, T start) where T : notnull =>
        SaveJson.Read(new JsonObject { ["it"] = JsonNode.Parse(json) }, "it", start, new ModLog("mine"), "the game");

    [Fact]
    public void EveryKindOfThingComesBackAsItWas()
    {
        SaveDocument document = Empty();
        var state = new Everything(0.1 + 0.2, Mood.VeryAngry, "à l'étroit \"ici\"", [new Part(double.Epsilon, false), new Part(-0.0, true)],
            new Dictionary<string, int> { ["b"] = 2, ["a"] = 1 }, new Vec3(1.0 / 3, 2, 3), new Quat(0.5, -0.5, 0.5, 0.5), new Part(5, true));
        new SaveWriter("mine", document).Write("it", state);
        new SaveWriter("mine", document).Write(new ShipId(3), "it", 7.5);

        Everything back = For("mine", document).Read("it", s_start);
        Assert.Equal((state.Exact, state.Mood, state.Text, state.Place, state.Turn, state.Maybe),
            (back.Exact, back.Mood, back.Text, back.Place, back.Turn, back.Maybe));
        Assert.Equal(state.Parts, back.Parts);
        Assert.Equal(["b", "a"], back.Counts.Keys);
        Assert.Equal(7.5, For("mine", document).Ships[0].Read("it", 0.0));

        // Each mod has its own.
        Assert.Same(s_start, For("other", document).Read("it", s_start));
        Assert.Equal(0.0, For("other", document).Ships[0].Read("it", 0.0));
    }

    [Fact]
    public void AnOlderSaveIsMadeToFit()
    {
        // Without a key, with one that is gone, and with an array that was longer or shorter.
        Everything old = ReadFrom("""{ "exact": 2, "warp": 9, "parts": [{ "size": 7 }, { "size": 8, "fine": false }, { "size": 9 }] }""", s_start);
        Assert.Equal((2, Mood.Calm, ""), (old.Exact, old.Mood, old.Text));
        Assert.Equal([new Part(7, true), new Part(8, false)], old.Parts);
        Assert.Equal([new Part(7, true), new Part(2, true)], ReadFrom("""{ "parts": [{ "size": 7 }] }""", s_start).Parts);

        // Of another kind, or with a name that is gone, a value is as in a new game, and the rest as saved.
        old = ReadFrom("""{ "exact": "much", "mood": "sulky", "text": "kept", "place": 5, "parts": null }""", s_start);
        Assert.Equal((1, Mood.Calm, "kept", s_start.Place), (old.Exact, old.Mood, old.Text, old.Place));
        Assert.Equal(s_start.Parts, old.Parts);
        Assert.Same(s_start, ReadFrom("7", s_start));
        Assert.Equal(4, ReadFrom("null", 4));
    }

    // Somebody as they are now. The save is from when they had a name and a job, and trust.
    private sealed record Person(string Name, double Trust, string Home, Mood Mood = Mood.VeryAngry, Quat Facing = default, Part? Tool = null)
    {
        public int Debts { get; init; } = 12;
        public bool Known => Trust > 0;
    }

    private sealed record Crew(List<Person> People, Dictionary<string, int> Cargo, Person? Captain);

    [Fact]
    public void ListsKeepEveryItemHoweverTheItemsChanged()
    {
        var start = new Crew([new Person("New", 0, "Earth")], new Dictionary<string, int> { ["neon"] = 1, ["water"] = 1 }, null);
        Crew crew = ReadFrom("""
            {
                "people": [
                    { "name": "Ada", "job": "cook", "trust": 0.5, "known": true },
                    { "name": "Bo", "trust": "some", "mood": "sulky", "tool": { "size": 3 } },
                    { "name": "Cy", "trust": 0.9, "home": "Moon", "debts": 3, "mood": "calm" }
                ],
                "cargo": { "neon": 5, "steel": 9 },
                "captain": { "name": "Ada", "trust": 0.5 }
            }
            """, start);
        Assert.Equal(["Ada", "Bo", "Cy"], crew.People.Select(p => p.Name));
        Assert.Equal((0.5, "", Mood.VeryAngry, 12), (crew.People[0].Trust, crew.People[0].Home, crew.People[0].Mood, crew.People[0].Debts));
        Assert.Equal((0, Mood.VeryAngry, new Part(3, false)), (crew.People[1].Trust, crew.People[1].Mood, crew.People[1].Tool));
        Assert.Equal((0.9, "Moon", Mood.Calm, 3), (crew.People[2].Trust, crew.People[2].Home, crew.People[2].Mood, crew.People[2].Debts));
        Assert.Equal(new Dictionary<string, int> { ["neon"] = 5, ["steel"] = 9 }, crew.Cargo);
        Assert.Equal("Ada", crew.Captain?.Name);

        // Nobody left is nobody, not who a new game begins with.
        Assert.Empty(ReadFrom("""{ "people": [] }""", start).People);
        Assert.Equal([1, 2, 3], ReadFrom("[1, 2, 3]", (int[])[7]));
    }

    [Fact]
    public void AnOlderFormatGoesThroughEveryStepSince()
    {
        Assert.Equal(SaveJson.Format, SaveJson.Upgrades.Count + 1);
        Action<JsonObject>[] steps =
        [
            save => save["ships"] = new JsonArray(save["ship"]!.DeepClone()),
            save => save["count"] = save["ships"]!.AsArray().Count,
        ];
        var first = new JsonObject { ["format"] = 1, ["ship"] = "a" };
        SaveJson.Upgrade(first, 1, steps);
        Assert.Equal((3, 1), ((int)first["format"]!, (int)first["count"]!));
        var second = new JsonObject { ["format"] = 2, ["ships"] = new JsonArray("a", "b") };
        SaveJson.Upgrade(second, 2, steps);
        Assert.Equal((3, 2), ((int)second["format"]!, (int)second["count"]!));
        var last = new JsonObject { ["format"] = 3 };
        SaveJson.Upgrade(last, 3, steps);
        Assert.False(last.ContainsKey("count"));
    }

    [Fact]
    public void AShipThatHungOverTheEarthIsPutInOrbit()
    {
        var save = (JsonObject)JsonNode.Parse("""
            {
                "format": 1,
                "ships": [
                    { "position": [7771000, -6121000, -700000], "velocity": [1, 2, 3], "near": { "body": "base:earth", "at": [1000000, -6121000, -700000] } },
                    { "position": [1000000, 650000, -700000], "velocity": [0, 0, 0], "near": { "body": "base:earth", "at": [1000000, -6121000, -700000] } },
                    { "position": [7e6, 0, 0], "velocity": [0, 0, 0], "near": { "body": "other:mars", "at": [0, 0, 0] } },
                    { "position": [7e6, 0, 0], "velocity": [0, 0, 0], "near": null }
                ]
            }
            """)!;
        SaveJson.Upgrade(save, 1, [SaveUpgrades.IntoOrbit]);
        Vec3 Velocity(int ship) => save["ships"]![ship]!["velocity"].Deserialize<Vec3>(SaveJson.Options);

        // 400 km up on the equator at +X, east is -Z.
        Assert.Equal((1.0, 2.0), (Velocity(0).X, Velocity(0).Y));
        Assert.InRange(Velocity(0).Z, 3 - 7673, 3 - 7672);
        Assert.InRange(Velocity(1).Length, 7672, 7673);
        Assert.Equal(0, Velocity(1).Y);
        Assert.Equal(default, Velocity(2));
        Assert.Equal(default, Velocity(3));
        Assert.Equal(2, (int)save["format"]!);
    }

    [Fact]
    public void AShipOfAStillWorldIsPutAboutTheBodyThatPullsOnHer()
    {
        var save = (JsonObject)JsonNode.Parse("""
            {
                "format": 2,
                "ships": [
                    { "position": [7771000, -6121000, -700000], "velocity": [1, 2, 3], "near": { "body": "base:earth", "at": [1000000, -6121000, -700000] } },
                    { "position": [300000000, 2000000, 0], "velocity": [1, 2, 3], "near": { "body": "base:moon", "at": [300000000, 0, 0] } },
                    { "position": [200000000, -6121000, -700000], "velocity": [1, 2, 3], "near": { "body": "base:moon", "at": [300000000, 0, 0] } },
                    { "position": [7, 8, 9], "velocity": [0, 0, 0], "near": null }
                ]
            }
            """)!;
        SaveJson.Upgrade(save, 2, [_ => throw new InvalidOperationException(), SaveUpgrades.AboutABody]);
        (string? Around, Vec3 Place) Ship(int ship) =>
            ((string?)save["ships"]![ship]!["around"], save["ships"]![ship]!["position"].Deserialize<Vec3>(SaveJson.Options));
        Assert.Equal(("base:earth", new Vec3(6771000, 0, 0)), Ship(0));
        Assert.Equal(("base:moon", new Vec3(0, 2000000, 0)), Ship(1));

        // Nearer to the Moon than to the Earth, and the Earth's all the same.
        Assert.Equal(("base:earth", new Vec3(199000000, 0, 0)), Ship(2));
        Assert.Equal((null, new Vec3(7, 8, 9)), Ship(3));
        Assert.All(save["ships"]!.AsArray(), ship => Assert.False(ship!.AsObject().ContainsKey("near")));
        Assert.Equal((0.0, 3), ((double)save["clock"]!, (int)save["format"]!));
    }

    [Fact]
    public void AShipWithoutListsHasThemAtTheirTop()
    {
        var save = (JsonObject)JsonNode.Parse("""{ "format": 3, "ships": [{ "id": 1 }, { "id": 2 }] }""")!;
        SaveJson.Upgrade(save, 3, SaveJson.Upgrades);
        Assert.All(save["ships"]!.AsArray(), ship => Assert.Empty(ship!["scrolls"]!.AsObject()));
        Assert.Equal(4, (int)save["format"]!);
    }

    [Fact]
    public void MistakesInWritingAreNamed()
    {
        var writer = new SaveWriter("mine", Empty());
        writer.Write("it", 1);
        Assert.Contains("\"it\"", Assert.Throws<ArgumentException>(() => writer.Write("it", 2)).Message);
        Assert.Contains("ship 4", Assert.Throws<ArgumentException>(() => writer.Write(new ShipId(4), "it", 2)).Message);
        Assert.Throws<ArgumentException>(() => writer.Write("nan", double.NaN));
    }
}
