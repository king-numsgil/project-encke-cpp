# Using another mod

A mod can call the public code of another, the game's own (`base`) included. This
page builds `polite`, which borrows its greeting from the `hello` of
[Your first mod](first-mod.md). All of it is in
[`examples/polite/`](examples/polite/).

## Say so, twice

In `mod.json`, for the game, which then loads `hello` first and refuses to start
without it:

```json
{
    "id": "polite",
    "name": "Polite",
    "version": "1.0.0",
    "encke": "0.1.0",
    "assembly": "Polite.dll",
    "dependencies": {
        "hello": "1.0.0"
    }
}
```

In `Polite.csproj`, for the compiler:

```xml
<Project Sdk="Microsoft.NET.Sdk">
    <ItemGroup>
        <!--
            Compile against Hello, but do not copy its DLL into this mod: the
            game shares the one that is already loaded.
        -->
        <ProjectReference Include="../hello/Hello.csproj" Private="false" ExcludeAssets="runtime" />
    </ItemGroup>
</Project>
```

Forget the first and the game tells you: `polite uses Hello, so its mod.json must
have hello in "dependencies"`.

## Then use it

```csharp
using Encke;
using Hello;

namespace Polite;

// Uses another mod's code. mod.json lists "hello" under "dependencies", so
// Hello has always loaded before this does.
public sealed class PoliteMod : IMod
{
    public void OnLoad(ModContext context)
    {
        context.Log.Info($"{Greeting.For("pilot")} How are you?");
    }
}
```

When the game ends it goes the other way round: `polite` is told before `hello`
is, so what you depend on is there to the last.

## Being depended on

- Whatever you make `public` is a promise to the mods that use it. Keep the rest
  `internal`, and raise the major version when you break a promise.
- A mod need not have a class implementing `IMod`. Without one it is a library:
  others can use its types, and the game calls nothing in it.
- Two mods cannot need each other. Put what they share in a third.

## NuGet packages

Add a `PackageReference` as in any C# project. The package's DLLs are copied into
your mod's folder, and are yours alone: another mod can bring another version of
the same package without either noticing. That also means that a package's types
cannot pass between two mods that each bring their own.
