<#
.SYNOPSIS
    Builds the `package` preset and zips what a player needs, .NET included.

.DESCRIPTION
    Writes build/dist/encke-dev-<yyyymmdd>-win64.zip, with the same files in a
    folder beside it, and the executable's debug information in a .debug file,
    which is not for sending: keep it to read a crash of that zip with
    (gdb -s encke-dev-....debug -e encke.exe). Uploads nothing.

.EXAMPLE
    package\package.ps1

.EXAMPLE
    package\package.ps1 -Toolchain C:\msys64\ucrt64
#>
[CmdletBinding()]
param(
    # The UCRT64 toolchain that the preset builds with.
    [string]$Toolchain = "F:\msys2\ucrt64",

    # What the package is dated.
    [datetime]$Date = (Get-Date),

    # Where the .NET runtime to ship is installed.
    [string]$DotNet = (Join-Path $env:ProgramFiles "dotnet"),

    # Take the build as it is.
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root "build\package"
$Dist = Join-Path $Root "build\dist"
$Name = "encke-dev-$($Date.ToString("yyyyMMdd"))-win64"
$Stage = Join-Path $Dist $Name
$Zip = "$Stage.zip"

$env:PATH = "$(Join-Path $Toolchain "bin");$env:PATH"

function Invoke-Checked
{
    param([string]$Exe, [string[]]$Arguments)

    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0)
    {
        throw "$Exe failed with exit code $LASTEXITCODE."
    }
}

function Copy-Into
{
    param([string]$From, [string]$To)

    New-Item -ItemType Directory -Force (Split-Path -Parent $To) | Out-Null
    Copy-Item -LiteralPath $From -Destination $To -Recurse
}

if (-not $SkipBuild)
{
    Push-Location $Root
    try
    {
        if (-not (Test-Path -LiteralPath (Join-Path $Build "CMakeCache.txt")))
        {
            Invoke-Checked "cmake" @("--preset", "package")
        }
        Invoke-Checked "cmake" @("--build", "--preset", "package")
    }
    finally
    {
        Pop-Location
    }
}

# Only what this script made for the same date.
foreach ($old in @($Stage, $Zip, "$Stage.debug"))
{
    if (Test-Path -LiteralPath $old)
    {
        Remove-Item -LiteralPath $old -Recurse -Force
    }
}
New-Item -ItemType Directory -Force $Stage | Out-Null

# --- the game ---

$Exe = Join-Path $Build "encke.exe"
Invoke-Checked "objcopy" @("--only-keep-debug", $Exe, "$Stage.debug")
Invoke-Checked "objcopy" @("--strip-all", $Exe, (Join-Path $Stage "encke.exe"))

New-Item -ItemType Directory (Join-Path $Stage "shaders") | Out-Null
Copy-Item (Join-Path $Build "shaders\*.spv") (Join-Path $Stage "shaders")
Copy-Into (Join-Path $Build "managed") (Join-Path $Stage "managed")
Copy-Into (Join-Path $Build "mods") (Join-Path $Stage "mods")
Copy-Into (Join-Path $Root "assets") (Join-Path $Stage "assets")

# --- .NET, laid out as an installation, which is how the engine finds it ---

$Version = Get-ChildItem -LiteralPath (Join-Path $DotNet "shared\Microsoft.NETCore.App") -Directory |
    Where-Object { $_.Name -match "^10\.0\.\d+$" -and (Test-Path -LiteralPath (Join-Path $DotNet "host\fxr\$($_.Name)\hostfxr.dll")) } |
    Sort-Object { [version]$_.Name } | Select-Object -Last 1 -ExpandProperty Name
if (-not $Version)
{
    throw "No .NET 10 runtime under $DotNet."
}
foreach ($part in @("host\fxr\$Version", "shared\Microsoft.NETCore.App\$Version", "LICENSE.txt", "ThirdPartyNotices.txt"))
{
    Copy-Into (Join-Path $DotNet $part) (Join-Path $Stage "dotnet\$part")
}

# --- words ---

Copy-Item -LiteralPath (Join-Path $PSScriptRoot "README.txt") -Destination $Stage

$Licences = Join-Path $Stage "licences"
Copy-Into (Join-Path $Root "LICENSE") (Join-Path $Licences "encke.txt")
Copy-Into (Join-Path $Root "assets\models\CREDITS.md") (Join-Path $Licences "models.txt")
Copy-Into (Join-Path $Root "assets\textures\CREDITS.md") (Join-Path $Licences "textures.txt")
Copy-Into (Join-Path $Root "assets\fonts\ProggyForever-LICENSE.txt") (Join-Path $Licences "proggyforever.txt")
Copy-Into (Join-Path $Root "mods\base\fonts\Sora-LICENSE.txt") (Join-Path $Licences "sora.txt")
Copy-Into (Join-Path $DotNet "LICENSE.txt") (Join-Path $Licences "dotnet.txt")

# vcpkg's; Catch2 is in the tests alone, and the loader is not linked.
Get-ChildItem -LiteralPath (Join-Path $Build "vcpkg_installed\x64-mingw-static\share") -Directory |
    Where-Object { $_.Name -notin @("catch2", "vulkan", "vulkan-loader") -and (Test-Path -LiteralPath (Join-Path $_.FullName "copyright")) } |
    ForEach-Object { Copy-Item -LiteralPath (Join-Path $_.FullName "copyright") -Destination (Join-Path $Licences "$($_.Name).txt") }

# CPM's, from the folders this build used.
$Ninja = Get-Content -Raw -LiteralPath (Join-Path $Build "build.ninja")
foreach ($package in @("imgui", "implot", "mimalloc"))
{
    if ($Ninja -notmatch "\.cpm/$package/(\w+)")
    {
        throw "The build does not say where $package is."
    }
    $text = Get-ChildItem (Join-Path $Root ".cpm\$package\$($Matches[1])\LICENSE*") | Select-Object -First 1
    Copy-Item -LiteralPath $text.FullName -Destination (Join-Path $Licences "$package.txt")
}

# The toolchain's own runtime, linked in.
$Runtime = Join-Path $Toolchain "share\licenses"
Copy-Item -LiteralPath (Join-Path $Runtime "gcc\COPYING3") -Destination (Join-Path $Licences "gcc-gpl3.txt")
Copy-Item -LiteralPath (Join-Path $Runtime "gcc\COPYING.RUNTIME") -Destination (Join-Path $Licences "gcc-runtime-exception.txt")
Copy-Item -LiteralPath (Join-Path $Runtime "crt\COPYING.MinGW-w64-runtime.txt") -Destination (Join-Path $Licences "mingw-w64-runtime.txt")
Copy-Item -LiteralPath (Join-Path $Runtime "libwinpthread\COPYING") -Destination (Join-Path $Licences "winpthreads.txt")

# --- what would only fail on somebody else's machine ---

# A checkout without LFS has small text files for its textures and models.
$Pointers = Get-ChildItem -LiteralPath $Stage -Recurse -File |
    Where-Object { $_.Length -lt 200 -and (Get-Content -LiteralPath $_.FullName -TotalCount 1) -like "version https://git-lfs*" }
if ($Pointers)
{
    throw "Git LFS has not fetched $($Pointers[0].FullName); run git lfs pull."
}

# The source tree, which is not there.
$Bytes = [System.Text.Encoding]::Latin1.GetString([System.IO.File]::ReadAllBytes((Join-Path $Stage "encke.exe")))
foreach ($folder in @("assets", "cache"))
{
    if ($Bytes.Contains("$($Root.Replace("\", "/"))/$folder"))
    {
        throw "encke.exe has the path of this machine's $folder folder in it."
    }
}

# DLLs of the toolchain's, which nobody else has.
$Imports = & objdump -p $Exe | Select-String "DLL Name: (.+)" | ForEach-Object { $_.Matches[0].Groups[1].Value.Trim() }
$Foreign = $Imports | Where-Object { Test-Path -LiteralPath (Join-Path $Toolchain "bin\$_") }
if ($Foreign)
{
    throw "encke.exe needs $($Foreign -join ", ")."
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($Stage, $Zip, [System.IO.Compression.CompressionLevel]::Optimal, $true)

$Files = Get-ChildItem -LiteralPath $Stage -Recurse -File
"{0}: {1:F0} MB, {2} files, {3:F0} MB unpacked, .NET {4}" -f $Zip, ((Get-Item -LiteralPath $Zip).Length / 1MB),
    $Files.Count, (($Files | Measure-Object Length -Sum).Sum / 1MB), $Version
