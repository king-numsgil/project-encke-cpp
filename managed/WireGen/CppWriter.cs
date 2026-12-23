namespace Encke.WireGen;

/// <summary>The engine's side: src/mods/wire.generated.hpp.</summary>
public static class CppWriter
{
    /// <summary>The whole header.</summary>
    public static string Write(WireDescription description)
    {
        var code = new CodeText();
        code.Line("#pragma once");
        code.Line();
        code.Line("// Written by managed/WireGen from managed/wire.json. Change that instead.");
        code.Line();
        code.Line("#include \"core/types.hpp\"");
        code.Line();
        code.Open("namespace encke::mods::wire");
        code.Comment("// ", "A hash of everything below but its comments: two builds with the same one agree on it all.");
        code.Line($"inline constexpr u64 kVersion = 0x{description.Version():x16};");

        // Before anything that points to them, in whichever order they come.
        code.Line();
        foreach (string name in description.Structs.Select(s => s.Name).Concat(description.Tables.Select(t => t.Name)))
        {
            code.Line($"struct {name};");
        }

        foreach (WireEnum e in description.Enums)
        {
            code.Line();
            code.Comment("// ", e.Doc);
            code.Open($"enum class {e.Name} : {description.Resolve(e.Type).Cpp}");
            foreach (WireValue value in e.Values)
            {
                code.Comment("// ", value.Doc);
                code.Line($"{CodeText.Pascal(value.Name)} = {value.Value},");
            }
            code.Close("};");
        }

        foreach (WireStruct s in description.Structs)
        {
            code.Line();
            code.Comment("// ", s.Doc);
            code.Open($"struct {s.Name}");
            foreach (WireField field in s.Fields)
            {
                code.Comment("// ", field.Doc);
                code.Line($"{description.Resolve(field.Type).Cpp} {field.Name};");
            }
            code.Close("};");

            (IReadOnlyList<int> offsets, int size) = description.Layout(s);
            code.Line($"static_assert(sizeof({s.Name}) == {size});");
            for (int i = 0; i < offsets.Count; ++i)
            {
                code.Line($"static_assert(offsetof({s.Name}, {s.Fields[i].Name}) == {offsets[i]});");
            }
        }

        foreach (WireTable table in description.Tables)
        {
            code.Line();
            code.Comment("// ", table.Doc);
            code.Open($"struct {table.Name}");
            foreach (WireFunction function in table.Functions)
            {
                string parameters = string.Join(", ",
                    function.Parameters.Select(p => $"{description.Resolve(p.Type).Cpp} {p.Name}"));
                code.Comment("// ", function.Doc);
                // noexcept: an exception must not unwind into .NET's frames.
                code.Line($"{description.Resolve(function.Returns).Cpp} (*{function.Name})({parameters}) noexcept;");
            }
            code.Close("};");
            code.Line($"static_assert(sizeof({table.Name}) == {table.Functions.Count * 8});");
            for (int i = 0; i < table.Functions.Count; ++i)
            {
                code.Line($"static_assert(offsetof({table.Name}, {table.Functions[i].Name}) == {i * 8});");
            }
        }

        code.Close();
        return code.ToString();
    }
}
