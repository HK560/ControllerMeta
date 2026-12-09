[CmdletBinding()]
param(
    [ValidateSet("All", "Frontend", "Backend")]
    [string]$Scope = "All",

    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",

    [switch]$SkipTests,
    [switch]$SkipBuild,
    [switch]$SkipInstall,
    [switch]$SkipRestore,
    [switch]$SteamBuild,
    [switch]$Rc,
    [string]$RcVersion = '',

    [string]$PlatformToolset,
    [string]$OutDir
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$repoRoot = Split-Path -Parent $PSScriptRoot
$frontendRoot = Join-Path $repoRoot "frontend"
$backendScript = Join-Path $PSScriptRoot "verify_backend.ps1"
$stepResults = [System.Collections.Generic.List[object]]::new()

try {
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
} catch {
    # 某些非交互宿主不允许修改控制台编码，不影响命令执行。
}

function Write-CommandLine {
    param(
        [Parameter(Mandatory)][string]$FilePath,
        [string[]]$Arguments = @()
    )

    $parts = @($FilePath) + $Arguments
    $quoted = foreach ($part in $parts) {
        if ($part -match '\s') {
            '"' + $part.Replace('"', '\"') + '"'
        } else {
            $part
        }
    }
    Write-Host ("    > " + ($quoted -join " ")) -ForegroundColor DarkGray
}

function Invoke-NativeCommand {
    param(
        [Parameter(Mandatory)][string]$FilePath,
        [string[]]$Arguments = @(),
        [string]$WorkingDirectory = $repoRoot
    )

    Write-CommandLine -FilePath $FilePath -Arguments $Arguments
    Push-Location $WorkingDirectory
    try {
        & $FilePath @Arguments
        $exitCode = $LASTEXITCODE
    } finally {
        Pop-Location
    }

    if ($exitCode -ne 0) {
        throw "Command failed with exit code ${exitCode}: $FilePath"
    }
}

function Invoke-VerifyStep {
    param(
        [Parameter(Mandatory)][string]$Name,
        [Parameter(Mandatory)][scriptblock]$Action
    )

    $stopwatch = [System.Diagnostics.Stopwatch]::StartNew()
    $status = "FAIL"
    Write-Host "`n==> $Name" -ForegroundColor Cyan
    try {
        & $Action
        $status = "PASS"
    } finally {
        $stopwatch.Stop()
        $stepResults.Add([pscustomobject]@{
            Status = $status
            Step = $Name
            Seconds = [math]::Round($stopwatch.Elapsed.TotalSeconds, 1)
        })
        $color = if ($status -eq "PASS") { "Green" } else { "Red" }
        Write-Host ("[{0}] {1} ({2:N1}s)" -f $status, $Name, $stopwatch.Elapsed.TotalSeconds) -ForegroundColor $color
    }
}

function Resolve-Command {
    param(
        [Parameter(Mandatory)][string]$Name,
        [Parameter(Mandatory)][string]$InstallHint
    )

    $command = Get-Command $Name -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $command) {
        throw "$Name was not found in PATH. $InstallHint"
    }
    return $command.Source
}

function Assert-FrontendPrerequisites {
    $node = Resolve-Command -Name "node" -InstallHint "Install Node.js 22.12 or newer."
    $pnpm = Resolve-Command -Name "pnpm" -InstallHint "Enable Corepack or install pnpm 10."

    $nodeVersionText = (& $node --version).Trim()
    if ($LASTEXITCODE -ne 0 -or $nodeVersionText -notmatch '^v(?<version>\d+\.\d+\.\d+)') {
        throw "Unable to determine the Node.js version."
    }
    $nodeVersion = [version]$Matches.version
    $minimumNodeVersion = [version]"22.12.0"
    if ($nodeVersion -lt $minimumNodeVersion) {
        throw "Node.js $nodeVersion is too old. Backend/frontend verification requires Node.js $minimumNodeVersion or newer."
    }

    if (-not (Test-Path (Join-Path $frontendRoot "pnpm-lock.yaml"))) {
        throw "frontend\pnpm-lock.yaml is missing."
    }

    return [pscustomobject]@{
        Node = $node
        Pnpm = $pnpm
    }
}

function Invoke-FrontendVerification {
    $tools = Assert-FrontendPrerequisites

    if (-not $SkipInstall) {
        Invoke-VerifyStep -Name "Frontend: install frozen dependencies" -Action {
            Invoke-NativeCommand -FilePath $tools.Pnpm -Arguments @(
                "-C", $frontendRoot,
                "install",
                "--frozen-lockfile",
                "--config.confirmModulesPurge=false"
            )
        }
    }

    if (-not $SkipTests) {
        Invoke-VerifyStep -Name "Frontend: all node:test suites" -Action {
            Invoke-NativeCommand -FilePath $tools.Pnpm -Arguments @(
                "-C", $frontendRoot,
                "run",
                "test"
            )
        }
    }

    if (-not $SkipBuild) {
        Invoke-VerifyStep -Name "Frontend: typecheck and production build" -Action {
            Invoke-NativeCommand -FilePath $tools.Pnpm -Arguments @(
                "-C", $frontendRoot,
                "run",
                "build"
            )
        }
    }
}

function Invoke-BackendVerification {
    if (-not (Test-Path $backendScript)) {
        throw "Backend verification script is missing: $backendScript"
    }

    $powerShell = Resolve-Command -Name "pwsh" -InstallHint "Install PowerShell 7."
    $arguments = @(
        "-NoProfile",
        "-ExecutionPolicy", "Bypass",
        "-File", $backendScript,
        "-Configuration", $Configuration
    )
    if ($SkipTests) { $arguments += "-SkipTests" }
    if ($SkipBuild) { $arguments += "-SkipBuild" }
    if ($SkipRestore) { $arguments += "-SkipRestore" }
    if ($SteamBuild) { $arguments += "-SteamBuild" }
    if ($Rc) { $arguments += "-Rc" }
    if ($RcVersion) { $arguments += @("-RcVersion", $RcVersion) }
    if ($PlatformToolset) { $arguments += @("-PlatformToolset", $PlatformToolset) }
    if ($OutDir) { $arguments += @("-OutDir", $OutDir) }

    Invoke-VerifyStep -Name "Backend: tests and build pipeline" -Action {
        Invoke-NativeCommand -FilePath $powerShell -Arguments $arguments
    }
}

$failureMessage = $null
$previousAppVersionOverride = $env:APP_VERSION_OVERRIDE
try {
    if ($SkipTests -and $SkipBuild) {
        throw "SkipTests and SkipBuild cannot be used together."
    }

    . (Join-Path $PSScriptRoot "resolve_version.ps1")
    $pkg = Get-Content (Join-Path $frontendRoot "package.json") -Raw | ConvertFrom-Json
    $targetVersion = Resolve-TargetAppVersion -BaseVersion $pkg.version -Rc:$Rc -RcVersion $RcVersion
    if ($Rc -or -not [string]::IsNullOrWhiteSpace($RcVersion)) {
        $env:APP_VERSION_OVERRIDE = $targetVersion
    }

    Write-Host "ControllerMeta verification" -ForegroundColor White
    Write-Host "  scope:         $Scope" -ForegroundColor DarkGray
    Write-Host "  configuration: $Configuration" -ForegroundColor DarkGray
    Write-Host "  version:       $targetVersion" -ForegroundColor DarkGray
    Write-Host "  tests:         $(if ($SkipTests) { 'skipped' } else { 'enabled' })" -ForegroundColor DarkGray
    Write-Host "  build:         $(if ($SkipBuild) { 'skipped' } else { 'enabled' })" -ForegroundColor DarkGray

    if ($Scope -eq "All" -or $Scope -eq "Frontend") {
        Invoke-FrontendVerification
    }
    if ($Scope -eq "All" -or $Scope -eq "Backend") {
        Invoke-BackendVerification
    }
} catch {
    $failureMessage = $_.Exception.Message
} finally {
    $env:APP_VERSION_OVERRIDE = $previousAppVersionOverride
    if ($stepResults.Count -gt 0) {
        Write-Host "`nVerification summary:" -ForegroundColor White
        $stepResults | Format-Table -AutoSize | Out-Host
    }
}

if ($failureMessage) {
    Write-Host "Verification FAILED: $failureMessage" -ForegroundColor Red
    exit 1
}

Write-Host "Verification passed." -ForegroundColor Green
exit 0
