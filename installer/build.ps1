param(
    [string]$OutputDirectory = (Join-Path $PSScriptRoot '..\dist'),
    [string]$Compiler = (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
    [string]$LegacyUcrt = (Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Redist\10.0.19041.0\ucrt\DLLs\x86'),
    [string]$HudGameDirectory,
    [string]$TextureArchive,
    [string]$XboxGlobal,
    [string]$XboxComplexDirectory,
    [string]$XboxAttribulator,
    [string]$XboxDotnet,
    [switch]$ConsoleUpdateOnly,
    [switch]$RuntimeOnly,
    [switch]$Compact,
    [string]$XboxVaultDirectory,
    [string]$VerifiedTexturePack,
    [string]$NtscMovieBundle,
    [string]$VehicleBundle,
    [string]$VerifiedRuntime,
    [string]$VerifiedRuntimeSha256,
    [string]$DiscxPayload,
    [string]$HevcInclude,
    [string]$HevcBundle,
    [string]$HbaoRuntime,
    [string]$MaterialOcclusionPack,
    [string]$RoadSurfacesPack,
    [string]$SolarOccluderDirectory,
    [string]$ScratchDirectory = ([IO.Path]::GetTempPath()),
    [string]$VerifiedCinematicCatalog
)

$ErrorActionPreference = 'Stop'
$project = Split-Path $PSScriptRoot
$includeConsoleVault = $XboxAttribulator -or $XboxVaultDirectory
$includeRemaster = $TextureArchive -or $VerifiedTexturePack
if ($Compact -and (-not $XboxComplexDirectory -or -not ($XboxGlobal -or $VerifiedRuntime) -or -not $includeConsoleVault -or
                   $RuntimeOnly -or $ConsoleUpdateOnly -or $includeRemaster)) {
    throw 'Compact setup requires XboxComplexDirectory, XboxGlobal or a verified console runtime, and either XboxAttribulator or XboxVaultDirectory. It excludes the 8K remaster, RuntimeOnly, and ConsoleUpdateOnly.'
}
if ($RuntimeOnly -and $HudGameDirectory) {
    throw 'Use either -RuntimeOnly or -HudGameDirectory.'
}
if ($includeConsoleVault -and -not $XboxComplexDirectory) {
    throw 'Supply -XboxComplexDirectory when including the console attribute vault.'
}
if ($XboxAttribulator -and $XboxVaultDirectory) {
    throw 'Use either -XboxAttribulator or -XboxVaultDirectory.'
}
if ($XboxDotnet -and -not $XboxAttribulator) {
    throw 'Supply -XboxAttribulator when using a portable x86 .NET host.'
}
if ($TextureArchive -and $VerifiedTexturePack) {
    throw 'Use either -TextureArchive or -VerifiedTexturePack.'
}
if ($VerifiedTexturePack -and $RuntimeOnly) {
    throw 'The verified 8K pack is for the complete installer.'
}
if ($ConsoleUpdateOnly -and (-not $XboxComplexDirectory -or $RuntimeOnly -or $includeRemaster)) {
    throw 'The console update requires -XboxComplexDirectory and an existing Unlimited installation.'
}
if ($NtscMovieBundle -and ($Compact -or $RuntimeOnly -or $ConsoleUpdateOnly -or
    -not $includeRemaster -or -not $XboxComplexDirectory)) {
    throw '-NtscMovieBundle requires the full setup with the console pack and 8K remaster.'
}
if ($VerifiedCinematicCatalog -and (!$NtscMovieBundle -or !$HevcBundle)) {
    throw 'A separate verified catalog requires both HEVC and NTSC movie roots.'
}
if ($VehicleBundle -and -not $NtscMovieBundle) {
    throw '-VehicleBundle requires the Full Edition with disk spanning enabled.'
}
if (-not $RuntimeOnly -and -not $HudGameDirectory) {
    $HudGameDirectory = Join-Path $project 'Juego'
}
if (-not $RuntimeOnly -and -not (Test-Path -LiteralPath $HudGameDirectory -PathType Container)) {
    throw 'The complete installer requires a verified HD game folder. Set -HudGameDirectory to that folder.'
}

if (($VerifiedRuntime -and $VerifiedRuntimeSha256 -notmatch '^[0-9a-f]{64}$') -or
    ($VerifiedRuntimeSha256 -and -not $VerifiedRuntime)) {
    throw 'Provide -VerifiedRuntime and its SHA-256 together.'
}
if ($HevcBundle -and -not ($VerifiedRuntime -or $HevcInclude)) {
    throw 'The HEVC bundle needs a verified HEVC-enabled runtime or matching -HevcInclude headers.'
}

$scratchRoot = (Resolve-Path -LiteralPath $ScratchDirectory).Path
$stage = Join-Path $scratchRoot ('unlimited-installer-' + [Guid]::NewGuid().ToString('N'))
$output = [IO.Path]::GetFullPath($OutputDirectory)
[void][IO.Directory]::CreateDirectory($stage)
[void][IO.Directory]::CreateDirectory($output)

try {
    $materials = ''
    $console = ''
    $platformLights = ''
    $worldGlobal = ''
    if ($XboxComplexDirectory) {
        $console = (Resolve-Path -LiteralPath $XboxComplexDirectory).Path
        $gameData = if ($HudGameDirectory) { $HudGameDirectory } else { Join-Path $project 'Juego' }
        $materials = Join-Path $stage 'ConsoleMaterials.bin'
        $worldGlobal = Join-Path $gameData 'GLOBAL/GlobalB.lzc'
        & py.exe -3 (Join-Path $PSScriptRoot 'compile_console_materials.py') (Join-Path $console 'ModData/LightMaterials') (Join-Path $gameData 'GLOBAL/GlobalB.lzc') $materials
        if ($LASTEXITCODE) { throw "Console material compilation failed ($LASTEXITCODE)" }
        $platformLights = Join-Path $stage 'ConsolePlatformLights.bin'
        & py.exe -3 (Join-Path $PSScriptRoot 'stage_console_platforms.py') $console (Join-Path $stage 'ConsolePlatforms') --lighting (Join-Path $gameData 'speed.exe') --lighting-output $platformLights
        if ($LASTEXITCODE) { throw "Console platform staging failed ($LASTEXITCODE)" }
        & py.exe -3 (Join-Path $PSScriptRoot 'stage_console_reflections.py') (Join-Path $gameData 'GLOBAL/DYNTEX.BIN') (Join-Path $console 'ModData/Textures/DYNAMICTEXTURES') (Join-Path $stage 'DYNTEX36.BIN')
        if ($LASTEXITCODE) { throw "Console reflection staging failed ($LASTEXITCODE)" }
        & py.exe -3 (Join-Path $PSScriptRoot 'stage_console_shader_textures.py') $gameData $console $stage
        if ($LASTEXITCODE) { throw "Console shader texture staging failed ($LASTEXITCODE)" }
        & py.exe -3 (Join-Path $PSScriptRoot 'stage_console_renderer.py') $console (Join-Path $stage 'WorldRenderer')
        if ($LASTEXITCODE) { throw "Console world renderer staging failed ($LASTEXITCODE)" }
    }
    $runtime = Join-Path $stage 'd3d9.dll'
    if ($VerifiedRuntime) {
        Copy-Item -LiteralPath $VerifiedRuntime -Destination $runtime
        if ((Get-FileHash -LiteralPath $runtime).Hash -ne $VerifiedRuntimeSha256) {
            throw 'The staged runtime does not match the requested SHA-256.'
        }
    } else {
        & (Join-Path $project 'build.ps1') -OutputFile $runtime -XboxGlobal $XboxGlobal -XboxMaterials $materials -XboxBarriers $console -XboxPlatformLights $platformLights -XboxWorldGlobal $worldGlobal -HevcInclude $HevcInclude
    }
    $aoVendor = Join-Path $project 'third-party/ambient-occlusion'
    $aoDestination = Join-Path $stage 'AmbientOcclusion'
    [void][IO.Directory]::CreateDirectory($aoDestination)
    $hbaoChecksums = [ordered]@{
        'GFSDK_SSAO_D3D11.win32.dll' = 'E43E9B92322017B9F6555028D26A1FC34E397DE587D2BC60B670AC2683A6D908'
        'GFSDK_SSAO_D3D12.win32.dll' = '7C7720D094EA618ACC1FBD50D53CA2F2F6C498D4AF0A42B667CE9DD41D94B566'
    }
    $revision = 'ea2885cfa9e07784648a028fdd0cb48a4c85da05'
    foreach ($hbaoName in $hbaoChecksums.Keys) {
        $hbaoDll = Join-Path $aoDestination $hbaoName
        $hbaoSource = Join-Path $project "dist/ambient-occlusion/upstream/HBAOPlus/lib/$hbaoName"
        if ($HbaoRuntime -and $hbaoName -eq 'GFSDK_SSAO_D3D11.win32.dll') { $hbaoSource = $HbaoRuntime }
        if (Test-Path -LiteralPath $hbaoSource -PathType Leaf) {
            Copy-Item -LiteralPath $hbaoSource -Destination $hbaoDll
        } else {
            Invoke-WebRequest -Uri "https://raw.githubusercontent.com/NVIDIAGameWorks/HBAOPlus/$revision/lib/$hbaoName" -OutFile $hbaoDll
        }
        if ((Get-FileHash -LiteralPath $hbaoDll).Hash -ne $hbaoChecksums[$hbaoName]) {
            throw "The HBAO+ runtime $hbaoName does not match the verified NVIDIA release."
        }
    }
    Copy-Item -LiteralPath (Join-Path $aoVendor 'hbao/LICENSE.txt') -Destination (Join-Path $aoDestination 'NVIDIA-HBAOPlus-LICENSE.txt')
    Copy-Item -LiteralPath (Join-Path $aoVendor 'cacao/license.txt') -Destination (Join-Path $aoDestination 'AMD-CACAO-LICENSE.txt')
    Copy-Item -LiteralPath (Join-Path $aoVendor 'cacao/NOTICES.txt') -Destination (Join-Path $aoDestination 'AMD-CACAO-NOTICES.txt')
    if ($DiscxPayload) {
        $discxSource = (Resolve-Path -LiteralPath $DiscxPayload).Path
        $discxDir = Join-Path $stage 'Discx'
        $sourceArchive = 'Source/ffmpeg-6.1.6.tar.xz'
        foreach ($file in @('UnlimitedDiscx.dll', 'FFmpeg-LGPL-2.1.txt', 'FFmpeg-Notice.md',
                            'Source/codec.cpp', 'Source/codec.hpp', 'Source/build.ps1',
                            'Source/build-ffmpeg.sh', $sourceArchive)) {
            $source = Join-Path $discxSource $file
            $target = Join-Path $discxDir $file
            [void][IO.Directory]::CreateDirectory((Split-Path -Parent $target))
            Copy-Item -LiteralPath $source -Destination $target
        }
        if ((Get-FileHash -LiteralPath (Join-Path $discxDir $sourceArchive)).Hash -ne
            'D4FCB164028DD3BEEE5D92C0AC72E46AAC6973C75EA12DC14DE07BF8F407370A') {
            throw 'The staged DISCX source archive does not match the verified FFmpeg release.'
        }
    } else {
        & (Join-Path $project 'third-party/discx-codec/build.ps1') -Destination $stage
    }
    $setupDll = Join-Path $stage 'unlimited-setup-private.dll'
    & i686-w64-mingw32-clang.exe -std=c17 -O2 -Wall -Wextra -Werror -nostdlib -shared -fno-stack-protector '-Wl,--entry,_DllMain@12' (Join-Path $PSScriptRoot 'setup_private.c') (Join-Path $PSScriptRoot 'setup_private.def') -lkernel32 -lbcrypt -o $setupDll
    if ($LASTEXITCODE) { throw "Setup DLL compilation failed ($LASTEXITCODE)" }

    if (-not $ConsoleUpdateOnly -and -not (Test-Path -LiteralPath (Join-Path $LegacyUcrt 'ucrtbase.dll') -PathType Leaf)) { throw "Missing the Windows SDK x86 UCRT redistributable: $LegacyUcrt" }
    $defines = @("/DBuildPayload=$stage", "/DLegacyUcrt=$LegacyUcrt")
    if ($MaterialOcclusionPack) {
        $materialPack = (Resolve-Path -LiteralPath $MaterialOcclusionPack).Path
        $materialTarget = Join-Path $stage 'MaterialOcclusion.bin'
        Copy-Item -LiteralPath $materialPack -Destination $materialTarget
        Push-Location $PSScriptRoot
        try {
            & py.exe -3 -c 'import sys; from pathlib import Path; from remaster_texture_bank import bank; from compile_textures import L8; sys.exit(not all(a.format == L8 for a in bank(Path(sys.argv[1])).values()))' $materialTarget
            if ($LASTEXITCODE) { throw 'The material occlusion pack is invalid.' }
        } finally {
            Pop-Location
        }
        $defines += '/DEmbeddedMaterialOcclusion'
    }
    if ($RoadSurfacesPack) {
        $roadPack = (Resolve-Path -LiteralPath $RoadSurfacesPack).Path
        $roadTarget = Join-Path $stage 'RoadSurfaces.bin'
        Copy-Item -LiteralPath $roadPack -Destination $roadTarget
        Push-Location $PSScriptRoot
        try {
            & py.exe -3 -c 'import sys; from pathlib import Path; from remaster_texture_bank import bank; assert all(a.format in (0x31545844, 0x35545844) for a in bank(Path(sys.argv[1])).values())' $roadTarget
            if ($LASTEXITCODE) { throw 'The road surfaces pack is invalid.' }
        } finally {
            Pop-Location
        }
        $defines += '/DEmbeddedRoadSurfaces'
    }
    if ($SolarOccluderDirectory) {
        $solarRoot = (Resolve-Path -LiteralPath $SolarOccluderDirectory).Path
        foreach ($name in @('SolarOccluders.bin','SolarOccluders360.bin')) {
            $source = Join-Path $solarRoot $name
            if ($name -eq 'SolarOccluders360.bin' -and !(Test-Path -LiteralPath $source -PathType Leaf)) { continue }
            $destination = Join-Path $stage $name
            Copy-Item -LiteralPath $source -Destination $destination
            Push-Location $PSScriptRoot
            try {
                & py.exe -3 -c 'from pathlib import Path; import sys; from stage_solar_occluders import check_pack; sys.exit(not check_pack(Path(sys.argv[1])))' $destination
                if ($LASTEXITCODE) { throw "Invalid solar occluder pack: $name" }
            } finally {
                Pop-Location
            }
        }
        $defines += '/DEmbeddedSolarOccluders'
        if (Test-Path -LiteralPath (Join-Path $stage 'SolarOccluders360.bin') -PathType Leaf) {
            $defines += '/DEmbeddedConsoleSolarOccluders'
        }
    }
    if ($HevcBundle) {
        $hevcRoot = (Resolve-Path -LiteralPath $HevcBundle).Path
        $catalogPath = if ($VerifiedCinematicCatalog) {
            (Resolve-Path -LiteralPath $VerifiedCinematicCatalog -ErrorAction Stop).ProviderPath
        } else { Join-Path $hevcRoot 'integration-verified.json' }
        $fullMovies = (Test-Path -LiteralPath $catalogPath -PathType Leaf) -and
                      (Test-Path -LiteralPath (Join-Path $hevcRoot 'MOVIES_HEVC') -PathType Container)
        if ($VerifiedCinematicCatalog -and !$fullMovies) {
            throw 'The verified remaster catalog needs a MOVIES_HEVC directory.'
        }
        if ($fullMovies) {
            if (!$NtscMovieBundle) { throw 'The full HEVC catalog requires its matching -NtscMovieBundle.' }
            $catalog = Get-Content -LiteralPath $catalogPath -Raw -Encoding UTF8 | ConvertFrom-Json
            # A final installation has both media directories, but not the temporary
            # NTSC staging manifest. Use the audited catalog as the source of hashes.
            # Each VP6 file is still verified against disk and the stock filename set.
            if ($VerifiedCinematicCatalog) {
                $tracks = @{ movies = @(foreach ($item in $catalog.files) {
                    [pscustomobject]@{ name = $item.companion; sha256 = $item.companion_sha256 }
                }) }
            } else {
                $tracks = Get-Content -LiteralPath (Join-Path $NtscMovieBundle 'archivos.json') -Raw -Encoding UTF8 | ConvertFrom-Json
            }
            $audioHashes = @{}
            foreach ($track in $tracks.movies) { $audioHashes.Add($track.name, $track.sha256) }
            if ($catalog.size -ne '3840x2160' -or $catalog.fps -ne 30 -or $catalog.scenes -ne 32 -or
                $catalog.files.Count -ne $audioHashes.Count -or $catalog.files.Count -ne 69) { throw 'Incomplete 4K catalog.' }
            $hevcRoot = Join-Path $hevcRoot 'MOVIES_HEVC'
            $masters = @{}
            $movieEntries = foreach ($movie in $catalog.files) {
                $name = $movie.filename
                $voice = $movie.companion
                if ($name -notmatch '^[a-z0-9_]+_(pal|ntsc)\.mp4$' -or $voice -ne [IO.Path]::ChangeExtension($name, '.vp6') -or
                    $movie.video_sha256 -notmatch '^[a-f0-9]{64}$' -or !$audioHashes.ContainsKey($voice) -or
                    $audioHashes[$voice] -ne $movie.companion_sha256) { throw "Invalid 4K cinematic or localized track: $name" }
                $audioHashes.Remove($voice)
                $source = Join-Path $hevcRoot $name
                $hash = (Get-FileHash -LiteralPath $source).Hash
                if ($hash -ne $movie.video_sha256) { throw "4K cinematic checksum mismatch: $name" }
                if (!$masters.ContainsKey($hash)) { $masters[$hash] = $source }
                'Source: "{0}"; DestDir: "{{app}}\MOVIES_HEVC"; DestName: "{1}"; Flags: ignoreversion nocompression; Check: NeedsHevcMovie(''{1}'', ''{2}'', ''{3}''); BeforeInstall: BackupOriginal(''MOVIES_HEVC\{1}'')' -f $masters[$hash], $name, $voice, $hash
            }
            if ($audioHashes.Count -or $masters.Count -ne $catalog.scenes) { throw 'Incomplete localized HEVC catalog.' }
            $movieInclude = Join-Path $stage 'EmbeddedHevcCatalog.iss'
            [IO.File]::WriteAllLines($movieInclude, [string[]]$movieEntries, [Text.UTF8Encoding]::new($true))
            $defines += "/DEmbeddedHevcCatalog=$movieInclude"
        }
        $hevcTarget = Join-Path $stage 'MOVIES_HEVC'
        $approvedFiles = @(
            'codec/avcodec-62.dll',
            'codec/avformat-62.dll',
            'codec/avutil-60.dll',
            'codec/COPYING.LGPLv2.1',
            'codec/FFmpeg-NOTICE.txt',
            'codec/FFmpeg-source.sha256',
            'codec/build_hevc_codec.sh'
        )
        if (!$fullMovies) { $approvedFiles += 'ealogo_spanish_pal.mp4' }
        foreach ($file in $approvedFiles) {
            $target = Join-Path $hevcTarget $file
            [void][IO.Directory]::CreateDirectory((Split-Path -Parent $target))
            Copy-Item -LiteralPath (Join-Path $hevcRoot $file) -Destination $target
        }
        $defines += '/DEmbeddedHevcOpening'
    }
    $filename = 'NFSMW-Unlimited-Setup.exe'
    if ($ConsoleUpdateOnly) {
        $defines += '/DConsoleUpdateOnly'
        $filename = 'NFSMW-Unlimited-Console-Update.exe'
    } elseif ($RuntimeOnly) {
        $defines += '/DRuntimeOnlyBuild'
        $filename = 'NFSMW-Unlimited-Runtime-Setup.exe'
    } else {
        if ($Compact) {
            $defines += '/DCompactBuild'
            $filename = 'NFSMW-Unlimited-Compact-Setup.exe'
        }
        $sourceRoot = (Resolve-Path -LiteralPath $HudGameDirectory).Path
        $manifestPath = Join-Path $PSScriptRoot 'upscaled-hud-checksums.tsv'
        $manifest = Import-Csv -LiteralPath $manifestPath -Delimiter "`t" -Header Relative, Original, HD
        $staged = [System.Collections.Generic.HashSet[string]]::new()
        $entries = foreach ($asset in $manifest) {
            $source = Join-Path $sourceRoot $asset.Relative
            if ((Get-FileHash -LiteralPath $source).Hash -ne $asset.HD) {
                throw "Unsupported HD asset: $($asset.Relative)"
            }
            if ($staged.Add($asset.HD)) {
                $target = Join-Path $stage ($asset.HD + '.hdasset')
                Copy-Item -LiteralPath $source -Destination $target
                if ((Get-FileHash -LiteralPath $target).Hash -ne $asset.HD) {
                    throw "Could not stage HD asset: $($asset.Relative)"
                }
                'Source: "{0}"; Flags: dontcopy' -f $target
            }
        }
        if (-not $staged.Count) { throw 'The HD payload is empty.' }
        $include = Join-Path $stage 'EmbeddedHudPayload.iss'
        [IO.File]::WriteAllLines($include, [string[]]$entries, [Text.UTF8Encoding]::new($true))
        $defines += "/DEmbeddedHudPayload=$include"
    }
    if ($NtscMovieBundle) {
        $bundle = (Resolve-Path -LiteralPath $NtscMovieBundle).Path
        $movieSource = Join-Path $bundle 'MOVIES_HD'
        $movieManifest = if ($VerifiedCinematicCatalog) { $tracks } else {
            Get-Content -LiteralPath (Join-Path $bundle 'archivos.json') -Raw | ConvertFrom-Json
        }
        $originals = Get-ChildItem -LiteralPath (Join-Path $sourceRoot 'MOVIES') -File -Filter '*.vp6'
        $remaining = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
        foreach ($original in $originals) {
            [void]$remaining.Add($original.Name)
        }
        if ($remaining.Count -eq 0) { throw 'The source game has no original cutscenes.' }
        $movieSources = @{}
        $movieEntries = foreach ($movie in ($movieManifest.movies | Sort-Object name)) {
            if ($movie.name -notmatch '^[a-z0-9_]+_(pal|ntsc)\.vp6$' -or
                $movie.sha256 -notmatch '^[0-9a-f]{64}$' -or -not $remaining.Remove($movie.name)) {
                throw "Unexpected or duplicate NTSC cutscene entry: $($movie.name)"
            }
            $moviePath = Join-Path $movieSource $movie.name
            if ((Get-FileHash -LiteralPath $moviePath).Hash -ne $movie.sha256) {
                throw "NTSC cutscene checksum mismatch: $($movie.name)"
            }
            # The same checked bytes can serve different localized filenames.
            if (-not $movieSources.ContainsKey($movie.sha256)) {
                $movieSources[$movie.sha256] = $moviePath
            }
            'Source: "{0}"; DestDir: "{{app}}\MOVIES_HD"; DestName: "{1}"; Flags: ignoreversion nocompression; Check: NeedsEmbeddedMovie(''{1}'', ''{2}''); BeforeInstall: BackupOriginal(''MOVIES_HD\{1}'')' -f $movieSources[$movie.sha256], $movie.name, $movie.sha256
        }
        if ($remaining.Count) {
            throw "The NTSC bundle lacks localizations from the source game: $(@($remaining) -join ', ')"
        }
        $movieInclude = Join-Path $stage 'EmbeddedNtscMovies.iss'
        [IO.File]::WriteAllLines($movieInclude, [string[]]$movieEntries, [Text.UTF8Encoding]::new($true))
        $defines += "/DEmbeddedNtscMovies=$movieInclude"
        Write-Output "Verified NTSC cutscenes: $($movieEntries.Count)"
    }
    if ($VehicleBundle) {
        $bundle = (Resolve-Path -LiteralPath $VehicleBundle).Path
        $vehicles = @(Get-Content -LiteralPath (Join-Path $bundle 'manifest.json') -Raw | ConvertFrom-Json)
        if ($vehicles.Count -eq 0) { throw 'The vehicle payload is empty.' }
        $vehiclePaths = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
        $vehicleChecks = [System.Collections.Generic.List[string]]::new()
        $vehicleEntries = foreach ($vehicle in $vehicles) {
            if ($vehicle.path -notmatch '^CARS/(?:[A-Z0-9_]+/(?:GEOMETRY|TEXTURES|VINYLS)|TEXTURES)\.BIN$' -or
                $vehicle.original -notmatch '^[0-9a-f]{64}$' -or $vehicle.sha256 -notmatch '^[0-9a-f]{64}$' -or
                -not $vehiclePaths.Add($vehicle.path)) {
                throw "Invalid or duplicate vehicle archive: $($vehicle.path)"
            }
            if ((Get-FileHash -LiteralPath (Join-Path $sourceRoot $vehicle.path)).Hash -ne $vehicle.original) {
                throw "Vehicle archive does not match the stock game: $($vehicle.path)"
            }
            $archive = Join-Path $bundle $vehicle.path
            if ((Get-FileHash -LiteralPath $archive).Hash -ne $vehicle.sha256) {
                throw "Vehicle archive checksum mismatch: $($vehicle.path)"
            }
            $relative = $vehicle.path.Replace('/', '\')
            'Source: "{0}"; DestDir: "{{app}}\{1}"; Flags: ignoreversion nocompression; Check: NeedsVehicleArchive({2}); BeforeInstall: BackupVehicleArchive({2})' -f $archive, (Split-Path -Parent $relative), $vehicleChecks.Count
            $vehicleChecks.Add(('{0}|{1}|{2}' -f $relative, $vehicle.original, $vehicle.sha256))
        }
        $vehicleInclude = Join-Path $stage 'EmbeddedVehicleArchives.iss'
        [IO.File]::WriteAllLines($vehicleInclude, [string[]]$vehicleEntries, [Text.UTF8Encoding]::new($true))
        [IO.File]::WriteAllLines((Join-Path $stage 'vehicle-archives.txt'), $vehicleChecks, [Text.Encoding]::ASCII)
        $defines += "/DEmbeddedVehicleArchives=$vehicleInclude"
        Write-Output "Verified vehicle archives: $($vehicleChecks.Count)"
    }
    if ($includeRemaster) {
        $textureTarget = Join-Path $stage 'UnlimitedTextures.bin'
        if ($VerifiedTexturePack) {
            $expected = 'F157F5AFA932976822B7C77D6296B90CC9ECA0EC9AD1B270E193FDB30B16A194'
            Copy-Item -LiteralPath $VerifiedTexturePack -Destination $textureTarget
            if ((Get-FileHash -LiteralPath $textureTarget).Hash -ne $expected) {
                throw 'The staged 8K texture pack does not match the verified v2.01 payload.'
            }
        } else {
            $textureSource = (Resolve-Path -LiteralPath $TextureArchive).Path
            & py.exe -3 (Join-Path $PSScriptRoot 'compile_textures.py') $textureSource $textureTarget
            if ($LASTEXITCODE) { throw "Texture compilation failed ($LASTEXITCODE)" }
        }
        $defines += '/DEmbeddedTextures'
    }
    if ($XboxComplexDirectory) {
        if (-not $ConsoleUpdateOnly) {
            $textureArgs = @('--xbox-complex', $gameData)
            $audioArgs = @()
            if ($Compact) {
                $textureArgs += '--deduplicate-content'
                $audioArgs += '--engines-only'
            }
            & py.exe -3 (Join-Path $PSScriptRoot 'compile_textures.py') $console (Join-Path $stage 'UnlimitedXboxTextures.bin') @textureArgs
            if ($LASTEXITCODE) { throw "Console texture compilation failed ($LASTEXITCODE)" }
            & py.exe -3 (Join-Path $PSScriptRoot 'stage_console_audio.py') $console $gameData $stage @audioArgs
            if ($LASTEXITCODE) { throw "Console audio staging failed ($LASTEXITCODE)" }
            if (-not $Compact) {
                Copy-Item -LiteralPath (Join-Path $console 'LICENSE') -Destination (Join-Path $stage 'Xbox360Stuff-LICENSE.txt')
            }
            $defines += '/DEmbeddedConsolePack'
        }
        $trackDelta = Join-Path $console 'Install-Part-3.ups'
        if ($Compact) {
            if ((Get-FileHash -LiteralPath $trackDelta).Hash -ne '62202B1B3D7AFB3CA8B285D326A06E6A3ABE063A22FC58127737C2CE63199849') {
                throw 'Unsupported console track delta'
            }
            Copy-Item -LiteralPath $trackDelta -Destination (Join-Path $stage 'ConsoleTrack.ups')
        } else {
            & py.exe -3 (Join-Path $PSScriptRoot 'stage_console_track.py') (Join-Path $gameData 'TRACKS/STREAML2RA.BUN') $trackDelta (Join-Path $stage 'STREAML2X6.BUN')
            if ($LASTEXITCODE) { throw "Console track staging failed ($LASTEXITCODE)" }
            $defines += '/DEmbeddedConsoleTrack'
        }
        $defines += '/DEmbeddedConsolePlatforms'
        if ($includeConsoleVault) {
            $vaultArgs = if ($XboxVaultDirectory) {
                @('--verified-vault-directory', $XboxVaultDirectory)
            } else {
                @('--attribulator', $XboxAttribulator)
                if ($XboxDotnet) { '--dotnet'; $XboxDotnet }
            }
            & py.exe -3 (Join-Path $PSScriptRoot 'stage_console_vault.py') $console (Join-Path $gameData 'GLOBAL') (Join-Path $stage 'ATTRIBUTE360.BIN') --alternative-output (Join-Path $stage 'ATTRIBX36ALT.BIN') @vaultArgs
            if ($LASTEXITCODE) { throw "Console vault staging failed ($LASTEXITCODE)" }
            $defines += '/DEmbeddedConsoleVault'
        }
    }
    & $Compiler @defines "/O$output" (Join-Path $PSScriptRoot 'Unlimited.iss')
    if ($LASTEXITCODE) { throw "Inno Setup compilation failed ($LASTEXITCODE)" }
    Write-Output (Join-Path $output $filename)
} finally {
    $resolvedStage = (Resolve-Path -LiteralPath $stage).Path
    if ((Split-Path -Parent $resolvedStage) -eq $scratchRoot.TrimEnd('\') -and
        (Split-Path -Leaf $resolvedStage) -match '^unlimited-installer-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $resolvedStage -Recurse
    }
}
