<#
.SYNOPSIS
    Runs scenarios in one process, then compares their captures.

.DESCRIPTION
    Every scenario named, or every one in scenarios/ that does not end by
    handing over to the user, runs in a single encke process: startup and the
    first settle, which build the octree and load the assets, are paid once.
    Between files the engine resets what a scenario changes (see
    App::reset_for_next_scenario). Then compare.ps1 checks each one's
    captures against the reference. Those of the last run are deleted first,
    so after a run that failed, what it did not get to is missing.

    Files whose startup settings (srgb_ui, collision_lod) differ cannot share
    a process; the engine refuses the run and says which. -Separate runs each
    file in a process of its own, as before. Files of the space scene run in
    a second process, after the field's, and files that name a set of "mods"
    in more, after those.

    The log of each process goes to out/run.log and out/run-space.log (or
    out/<name>.log with -Separate). Exits 1 if a scenario failed or a capture differs.

.EXAMPLE
    scenarios\run.ps1                       # every non-interactive scenario
    scenarios\run.ps1 walk, torchship       # these, in this order
    scenarios\run.ps1 -Preset release       # another build
    scenarios\run.ps1 -Separate             # one process per file
    scenarios\run.ps1 -ClearCache           # bake the surface map afresh; rarely needed
#>
param(
    [string[]] $Name,
    [string]   $Preset = "clang-sanitize",
    [switch]   $Separate,
    # Empty cache/ first, so the surface map is baked by this build and not
    # read from disk. Not for routine use: the cache is kept between runs
    # and retires stale files itself. Only for a change to the bake or the
    # ground rules whose captures show no diff.
    [switch]   $ClearCache
)

$ErrorActionPreference = "Stop"

$root = $PSScriptRoot
$repo = Split-Path $root -Parent
$exe  = Join-Path $repo "build\$Preset\encke.exe"
$out  = Join-Path $root "out"

if (-not (Test-Path $exe))
{
    throw "No $exe; build the $Preset preset first."
}

# The ASan runtime, for the sanitized build.
$env:PATH = "F:\msys2\clang64\bin;" + $env:PATH

if (-not $Name)
{
    # A scenario ending in "interactive" never quits.
    $Name = Get-ChildItem $root -Filter *.json |
        Where-Object { -not (Select-String -Path $_.FullName -Pattern '"op":\s*"interactive"' -Quiet) } |
        ForEach-Object BaseName
}

New-Item -ItemType Directory -Force $out | Out-Null
$files  = $Name | ForEach-Object { Join-Path $root "$_.json" }
$failed = $false

# The last run's captures go first. If this one fails before it makes its own,
# they would be compared in their place, and pass.
foreach ($scenario in $Name)
{
    $captures = Join-Path $out $scenario
    if (Test-Path $captures)
    {
        Get-ChildItem $captures -Filter *.png -File | Remove-Item
    }
}

# Once, by the first process; later ones read what it baked.
$clear = if ($ClearCache) { @("--clear-cache") } else { @() }

if ($Separate)
{
    foreach ($file in $files)
    {
        $base = [IO.Path]::GetFileNameWithoutExtension($file)
        & $exe @clear --scenario $file *> (Join-Path $out "$base.log")
        $clear = @()
        if ($LASTEXITCODE -ne 0)
        {
            Write-Host "$base failed (exit $LASTEXITCODE); see out\$base.log" -ForegroundColor Red
            $failed = $true
        }
    }
}
else
{
    # The scene is built at startup, so each has a process of its own.
    $space = @($files | Where-Object { Select-String -Path $_ -Pattern '"scene":\s*"space"' -Quiet })
    $field = @($files | Where-Object { $_ -notin $space })
    $runs  = @(@{ Files = $field; Log = "run.log" }, @{ Files = $space; Log = "run-space.log" })

    # So are the mods loaded: those with a set of their own, a process for each set.
    $sets = Select-String -Path $files -Pattern '"mods":\s*"(\w+)"' |
        ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique
    foreach ($set in $sets)
    {
        $with = '"mods":\s*"' + $set + '"'
        foreach ($run in $runs[0], $runs[1])
        {
            $own       = @($run.Files | Where-Object { Select-String -Path $_ -Pattern $with -Quiet })
            $run.Files = @($run.Files | Where-Object { $_ -notin $own })
            $runs += @{ Files = $own; Log = $run.Log.Replace(".log", "-$set.log") }
        }
    }
    foreach ($run in $runs)
    {
        if ($run.Files.Count -eq 0)
        {
            continue
        }
        $arguments = $run.Files | ForEach-Object { "--scenario"; $_ }
        & $exe @clear @arguments *> (Join-Path $out $run.Log)
        $clear = @()
        if ($LASTEXITCODE -ne 0)
        {
            Write-Host "the run failed (exit $LASTEXITCODE); see out\$($run.Log)" -ForegroundColor Red
            $failed = $true
        }
    }
}

& (Join-Path $root "compare.ps1") -Name $Name
if ($LASTEXITCODE -ne 0)
{
    $failed = $true
}

if ($failed)
{
    exit 1
}
