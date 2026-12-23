# mod.json

Every mod has one, at the top of its folder. The game reads them all before it
runs any mod's code.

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

| Key | Required | What it is |
| --- | --- | --- |
| `id` | yes | The mod's identity, for the game and for other mods. Lower case letters, digits and `_`, starting with a letter, and the same as the folder's name. `encke` is taken. Never change it once others have the mod. |
| `name` | yes | What people read. Anything but empty. |
| `version` | yes | The mod's own version. Raise it with every release. |
| `encke` | yes | The oldest version of Encke's API the mod works with. |
| `assembly` | no | The mod's DLL, a file name in the same folder. Leave it out for a mod without code. |
| `dependencies` | no | The mods this one needs, each by its id, with the oldest version that will do. They load first. |

`//` comments are allowed. A key that is not in the table is an error, so a
misspelt one is not passed over.

## Versions

A version is three numbers, `major.minor.patch`, and they make a promise:

- **patch** goes up when something is fixed;
- **minor** goes up when something is added;
- **major** goes up when something others may use has changed or gone.

So where a file asks for `1.2.0`, `1.2.0`, `1.2.7` and `1.5.0` will do, and
`1.1.9` and `2.0.0` will not. While the major number is 0, nothing is promised
from one minor to the next: `0.2.0` accepts `0.2.5` and not `0.3.0`.

There are no pre-release versions such as `1.0.0-beta`.

The version is written here only. Building the mod copies it into the DLL, and
the game refuses a DLL that says another.
