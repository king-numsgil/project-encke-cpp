using Encke.WireGen;

// WireGen <wire.json> <out.hpp> <out.cs>
//
// Each file is written only if its text changed, so that a change of comment
// in one does not recompile what includes the other.

if (args.Length != 3)
{
    Console.Error.WriteLine("usage: WireGen <wire.json> <out.hpp> <out.cs>");
    return 2;
}

try
{
    WireDescription description = WireDescription.Parse(File.ReadAllText(args[0]));
    WriteIfChanged(args[1], CppWriter.Write(description));
    WriteIfChanged(args[2], CSharpWriter.Write(description));
    return 0;
}
catch (WireException e)
{
    // The form IDEs and CMake recognise as an error in a file.
    Console.Error.WriteLine($"{args[0]}: error: {e.Message}");
    return 1;
}

static void WriteIfChanged(string path, string text)
{
    // Git may have checked the file out with CRLF.
    if (File.Exists(path) && File.ReadAllText(path).ReplaceLineEndings("\n") == text)
    {
        return;
    }
    File.WriteAllText(path, text);
    Console.WriteLine($"wrote {path}");
}
