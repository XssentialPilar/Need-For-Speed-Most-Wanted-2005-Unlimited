$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).ProviderPath
$work = Join-Path $project 'dist\texture-remaster-local'
$runtime = Join-Path $project 'dist\cinematics-ai-lab\.venv\Scripts'
$runner = Join-Path $PSScriptRoot 'run_texture_jobs.py'
$panel = Join-Path $PSScriptRoot 'texture_progress.py'
[IO.Directory]::CreateDirectory($work) | Out-Null

$heartbeat = Join-Path $work 'supervisor.json'
$running = $false
if (Test-Path -LiteralPath $heartbeat) {
    try {
        $status = Get-Content -LiteralPath $heartbeat -Raw | ConvertFrom-Json
        $age = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() - $status.time
        $running = $age -lt 10 -and $null -ne (Get-Process -Id $status.pid -ErrorAction SilentlyContinue)
    } catch {
        $running = $false
    }
}
if (-not $running) {
    Start-Process -FilePath (Join-Path $runtime 'python.exe') -ArgumentList @('-u', ('"{0}"' -f $runner)) `
        -WorkingDirectory $project -WindowStyle Hidden `
        -RedirectStandardOutput (Join-Path $work 'supervisor.log') `
        -RedirectStandardError (Join-Path $work 'supervisor-error.log')
}

Start-Process -FilePath (Join-Path $runtime 'pythonw.exe') -ArgumentList @('"{0}"' -f $panel) `
    -WorkingDirectory $project -WindowStyle Normal -RedirectStandardError (Join-Path $work 'panel-error.log')
