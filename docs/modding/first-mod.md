# Your first mod

This makes a mod that says hello in the game's log. You need Encke's source,
built once as its [README](../../README.md) describes. That includes the .NET 10
SDK, so there is nothing more to install.

## 1. Make a folder

In `mods/`, beside `base`, make a folder called `hello`. Its name is your mod's
id: lower case letters, digits and `_`, starting with a letter.

It will hold three files. You can type them in, or copy them from
[`examples/hello/`](examples/hello/).

## 2. Describe the mod

`mods/hello/mod.json`:

```json
{
    "id": "hello",
    "name": "Hello",
    "version": "1.0.0",
    "encke": "0.1.0",
    "assembly": "Hello.dll"
}
```

`encke` is the version of Encke's API the mod is made for, and `assembly` is the
DLL your code becomes. [mod.json](mod-json.md) explains every key.

## 3. Add a project

`mods/hello/Hello.csproj`:

```xml
<Project Sdk="Microsoft.NET.Sdk" />
```

That is all of it. The rest, Encke's API included, comes from
`mods/Directory.Build.props`, which .NET finds by itself. The project's file name
is the DLL's: `Hello.csproj` makes `Hello.dll`.

## 4. Write the code

`mods/hello/HelloMod.cs`:

```csharp
using Encke;

namespace Hello;

// The game looks for one public class that implements IMod, and creates it.
public sealed class HelloMod : IMod
{
    private ModContext? _context;

    // Called once, as the game starts.
    public void OnLoad(ModContext context)
    {
        _context = context;
        context.Log.Info(Greeting.For("world"));
    }

    // Called once, as it ends. A mod with nothing to do here can leave it out.
    public void OnShutdown()
    {
        _context?.Log.Info("Goodbye!");
    }
}

// Public, so another mod that depends on this one can call it.
public static class Greeting
{
    public static string For(string who) => $"Hello, {who}!";
}
```

`ModContext` is what the game knows of your mod: its id, its version, its folder
and its log. The game hands it over once, so keep it.

## 5. Build and run

Build Encke as you did before. It finds the new folder by itself. Then run it
from a terminal, and near the top of what it prints:

```
[info] .NET 10.0.15, Encke.Api 0.1.0
[info] [base] Encke 0.1.0 is ready
[info] [hello] Hello, world!
[info] mods: loaded base 0.1.0, hello 1.0.0
```

Close the game, and `[hello] Goodbye!` is one of the last lines.

After changing the code, close the game, build, and start it again. Mods cannot
be reloaded while it runs.

## If it does not work

The game stops before its window opens when anything is wrong with any mod, and
the log says what, one line for each mistake, starting with `mods:`. Some you
may meet:

| The log says | Because |
| --- | --- |
| `cannot read mod.json` | the folder has none, or it is named otherwise |
| `"id" is "Hello", but the folder is "hello"` | the two must be the same |
| `cannot read Hello.dll` | `assembly` does not match the project's file name, or the project was not built |
| `hello wants Encke 0.2.0, and this is 0.1.0` | the mod is made for another version of the game |
| `hello failed to load:` and an exception | your code threw; the lines after it say where, and so does the crash report whose path follows |

To be rid of a mod, delete its folder from `mods/` and build.
