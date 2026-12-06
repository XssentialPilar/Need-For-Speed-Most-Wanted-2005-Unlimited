param(
    [Parameter(Mandatory)][string]$Game,
    [Parameter(Mandatory)][string]$Payload
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $Game).ProviderPath
$payloadRoot = (Resolve-Path -LiteralPath $Payload).ProviderPath
$exe = Join-Path $root 'speed.exe'
$cars = Join-Path $root 'CARS'
$support = Join-Path $root 'UnlimitedCommunity'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf) -or -not (Test-Path -LiteralPath $support -PathType Container)) {
    throw 'Select a Most Wanted Unlimited installation.'
}

function AssertClosed {
    if (Get-Process speed -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }) {
        throw "Close Most Wanted before updating $root."
    }
}

function Digest([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}

AssertClosed
$lockPath = Join-Path $support 'vehicle-remaster.lock'
$lock = [IO.File]::Open($lockPath, 'OpenOrCreate', 'ReadWrite', 'None')
try {
    $manifest = ConvertFrom-Json -InputObject (Get-Content -LiteralPath (Join-Path $payloadRoot 'manifest.json') -Raw)
    if (-not $manifest.Count) { throw 'The vehicle payload is empty.' }
    $names = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    $pending = @(foreach ($entry in $manifest) {
        if ($entry.path -notmatch '^CARS/(?:[A-Z0-9_]+/(?:GEOMETRY|TEXTURES|VINYLS)|TEXTURES)\.BIN$' -or
            $entry.original -notmatch '^[0-9a-f]{64}$' -or $entry.sha256 -notmatch '^[0-9a-f]{64}$' -or
            -not $names.Add($entry.path)) {
            throw "Invalid or duplicate payload path: $($entry.path)"
        }
        if ((Digest (Join-Path $payloadRoot $entry.path)) -ne $entry.sha256) {
            throw "Payload checksum mismatch: $($entry.path)"
        }
        $existing = Digest (Join-Path $root $entry.path)
        if ($existing -eq $entry.sha256) { continue }
        if ($existing -ne $entry.original) { throw "The local file changed: $($entry.path)" }
        $entry
    })
    if (-not $pending.Count) {
        Write-Output 'The vehicle remaster is already installed and verified.'
        return
    }
    if (((Get-Item -LiteralPath $cars).Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        (Get-ChildItem -LiteralPath $cars -Recurse -Force -Attributes ReparsePoint | Select-Object -First 1)) {
        throw 'CARS contains a link. Use a normal local game directory.'
    }

    $backup = Join-Path $support ('BeforeUnlimited\Vehicles-' + [Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($backup)
    $prepared = Join-Path $backup 'CARS.prepared'
    $previous = Join-Path $backup 'CARS'
    Copy-Item -LiteralPath $cars -Destination $prepared -Recurse
    foreach ($entry in $pending) {
        $relative = $entry.path.Substring(5)
        $destination = Join-Path $prepared $relative
        Copy-Item -LiteralPath (Join-Path $payloadRoot $entry.path) -Destination $destination -Force
        if ((Digest $destination) -ne $entry.sha256 -or (Digest (Join-Path $root $entry.path)) -ne $entry.original) {
            throw "The source or destination changed during staging: $($entry.path)"
        }
    }
    AssertClosed
    [IO.Directory]::Move($cars, $previous)
    $published = $false
    try {
        [IO.Directory]::Move($prepared, $cars)
        $published = $true
        foreach ($entry in $manifest) {
            if ((Digest (Join-Path $root $entry.path)) -ne $entry.sha256) {
                throw "Installed checksum mismatch: $($entry.path)"
            }
        }
    } catch {
        if ($published) { [IO.Directory]::Move($cars, $prepared) }
        [IO.Directory]::Move($previous, $cars)
        throw
    }
    Write-Output "Verified $($manifest.Count) native CARS archives. Previous folder: $previous"
} finally {
    $lock.Dispose()
}
