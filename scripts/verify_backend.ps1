[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",

    [ValidateSet("x64", "Win32")]
    [string]$Platform = "x64",

    [switch]$SkipTests,
    [switch]$SkipBuild,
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
$projectPath = Join-Path $repoRoot "ControllerMeta.vcxproj"
$solutionPath = Join-Path $repoRoot "ControllerMeta.slnx"
$stepResults = [System.Collections.Generic.List[object]]::new()

try {
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
    $env:PYTHONUTF8 = "1"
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

function Resolve-MsBuild {
    $vswhereCandidates = @(
        (Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"),
        (Join-Path $env:ProgramFiles "Microsoft Visual Studio\Installer\vswhere.exe")
    )
    $vswhere = $vswhereCandidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if ($vswhere) {
        $found = & $vswhere -latest -products * `
            -requires Microsoft.Component.MSBuild Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -find "MSBuild\Current\Bin\MSBuild.exe" 2>$null
        $msbuildPath = $found | Select-Object -First 1
        if ($msbuildPath -and (Test-Path $msbuildPath)) {
            return $msbuildPath
        }
    }

    $msbuildCommand = Get-Command msbuild -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($msbuildCommand) {
        return $msbuildCommand.Source
    }

    throw "MSBuild with the C++ x64 toolchain was not found. Install Visual Studio 2022/2026 with 'Desktop development with C++'."
}

function Resolve-NuGet {
    $repoNuGet = Join-Path $repoRoot "nuget.exe"
    if (Test-Path $repoNuGet) {
        return $repoNuGet
    }

    $nugetCommand = Get-Command nuget -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($nugetCommand) {
        return $nugetCommand.Source
    }

    throw "nuget.exe was not found in the repository root or PATH."
}

function Resolve-Python {
    $pythonCommand = Get-Command python -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($pythonCommand) {
        $null = & $pythonCommand.Source --version 2>&1
        if ($LASTEXITCODE -eq 0) {
            return [pscustomobject]@{
                FilePath = $pythonCommand.Source
                PrefixArguments = @()
            }
        }
    }

    $pyLauncher = Get-Command py -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($pyLauncher) {
        $null = & $pyLauncher.Source -3 --version 2>&1
        if ($LASTEXITCODE -eq 0) {
            return [pscustomobject]@{
                FilePath = $pyLauncher.Source
                PrefixArguments = @("-3")
            }
        }
    }

    throw "Python 3 was not found in PATH."
}

function Resolve-PowerShell {
    $pwshCommand = Get-Command pwsh -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($pwshCommand) {
        return $pwshCommand.Source
    }

    $windowsPowerShell = Get-Command powershell.exe -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($windowsPowerShell) {
        return $windowsPowerShell.Source
    }

    throw "PowerShell was not found in PATH."
}

function Get-BuildOutputDirectory {
    if ($OutDir) {
        if ([System.IO.Path]::IsPathRooted($OutDir)) {
            $resolved = $OutDir
        } else {
            $resolved = Join-Path $repoRoot $OutDir
        }
        return [System.IO.Path]::GetFullPath($resolved)
    }

    return Join-Path $repoRoot (Join-Path $Platform $Configuration)
}

function Invoke-BackendTests {
    $python = Resolve-Python
    $powerShell = Resolve-PowerShell
    $tests = @(
        Get-ChildItem -Path $PSScriptRoot -Filter "test_*.py" -File
        Get-ChildItem -Path $PSScriptRoot -Filter "test_*.ps1" -File
    ) | Sort-Object Name

    if (-not $tests) {
        throw "No backend test scripts were found under scripts\."
    }

    foreach ($test in $tests) {
        $testPath = $test.FullName
        Invoke-VerifyStep -Name ("Backend test: " + $test.Name) -Action {
            if ($test.Extension -eq ".py") {
                $arguments = @($python.PrefixArguments) + @($testPath)
                Invoke-NativeCommand -FilePath $python.FilePath -Arguments $arguments
            } else {
                Invoke-NativeCommand -FilePath $powerShell -Arguments @(
                    "-NoProfile",
                    "-ExecutionPolicy", "Bypass",
                    "-File", $testPath
                )
            }
        }
    }
}

function Invoke-BackendRestore {
    $nuget = Resolve-NuGet
    Invoke-VerifyStep -Name "Backend: NuGet restore" -Action {
        Invoke-NativeCommand -FilePath $nuget -Arguments @(
            "restore",
            $solutionPath,
            "-NonInteractive"
        )
    }
}

function Invoke-BackendBuild {
    $msbuild = Resolve-MsBuild

    if ($Configuration -eq "Release" -and
        -not (Test-Path (Join-Path $repoRoot "frontend\dist\index.html"))) {
        throw "frontend\dist\index.html is missing. Build the frontend first or run scripts\verify.ps1 without -Scope Backend."
    }

    $outputDirectory = Get-BuildOutputDirectory
    $buildArguments = @(
        $projectPath,
        "/m",
        "/t:Build",
        "/p:Configuration=$Configuration",
        "/p:Platform=$Platform",
        "/nologo",
        "/verbosity:minimal"
    )
    if ($PlatformToolset) {
        $buildArguments += "/p:PlatformToolset=$PlatformToolset"
    }
    if ($OutDir) {
        $buildArguments += "/p:OutDir=$($outputDirectory.TrimEnd('\'))\"
    }
    if ($SteamBuild) {
        $buildArguments += "/p:EnableSteamBuild=true"
    } else {
        # 显式覆盖可能存在于当前或父目录的 Directory.Build.props（如私有主仓根目录的 Steam 本地配置）
        $buildArguments += "/p:EnableSteamBuild=false"
    }

    # BuildInfo 以 BUILD_VARIANT 生成对外变体元数据，不能受调用终端中的陈旧值影响。
    $previousBuildVariant = $env:BUILD_VARIANT
    $env:BUILD_VARIANT = if ($SteamBuild) { "steam" } else { "github" }
    try {
        Invoke-VerifyStep -Name "Backend: MSBuild $Configuration|$Platform" -Action {
            Invoke-NativeCommand -FilePath $msbuild -Arguments $buildArguments
        }
    } finally {
        if ($null -eq $previousBuildVariant) {
            Remove-Item Env:BUILD_VARIANT -ErrorAction SilentlyContinue
        } else {
            $env:BUILD_VARIANT = $previousBuildVariant
        }
    }

    Invoke-VerifyStep -Name "Backend: verify build outputs" -Action {
        $exePath = Join-Path $outputDirectory "ControllerMeta.exe"
        $pdbPath = Join-Path $outputDirectory "ControllerMeta.pdb"
        if (-not (Test-Path $exePath)) {
            throw "Expected executable was not produced: $exePath"
        }
        if ((Get-Item $exePath).Length -le 0) {
            throw "Built executable is empty: $exePath"
        }
        if ($Configuration -eq "Release" -and -not (Test-Path $pdbPath)) {
            throw "Expected release symbols were not produced: $pdbPath"
        }

        $resourceHeader = Join-Path $repoRoot "include\generated\frontend_resources.h"
        if ($Configuration -eq "Release" -and -not (Test-Path $resourceHeader)) {
            throw "Generated frontend resource manifest is missing: $resourceHeader"
        }
        Write-Host "    executable: $exePath" -ForegroundColor DarkGray
        if (Test-Path $pdbPath) {
            Write-Host "    symbols:    $pdbPath" -ForegroundColor DarkGray
        }
    }
}

$failureMessage = $null
$previousAppVersionOverride = $env:APP_VERSION_OVERRIDE
try {
    if ($SkipTests -and $SkipBuild) {
        throw "SkipTests and SkipBuild cannot be used together."
    }

    . (Join-Path $PSScriptRoot "resolve_version.ps1")
    $pkg = Get-Content (Join-Path $repoRoot "frontend\package.json") -Raw | ConvertFrom-Json
    $targetVersion = Resolve-TargetAppVersion -BaseVersion $pkg.version -Rc:$Rc -RcVersion $RcVersion
    if ($Rc -or -not [string]::IsNullOrWhiteSpace($RcVersion)) {
        $env:APP_VERSION_OVERRIDE = $targetVersion
    }

    Write-Host "ControllerMeta backend verification" -ForegroundColor White
    Write-Host "  configuration: $Configuration" -ForegroundColor DarkGray
    Write-Host "  platform:      $Platform" -ForegroundColor DarkGray
    Write-Host "  version:       $targetVersion" -ForegroundColor DarkGray
    Write-Host "  tests:         $(if ($SkipTests) { 'skipped' } else { 'enabled' })" -ForegroundColor DarkGray
    Write-Host "  build:         $(if ($SkipBuild) { 'skipped' } else { 'enabled' })" -ForegroundColor DarkGray

    # 后端测试会编译依赖 NuGet 包（GameInput SDK）的片段；必须在测试前完成还原，
    # 否则全新检出（如 GitHub Actions）会因 packages/ 不存在而失败。
    if (-not $SkipRestore) {
        Invoke-BackendRestore
    }
    if (-not $SkipTests) {
        Invoke-BackendTests
    }
    if (-not $SkipBuild) {
        Invoke-BackendBuild
    }
} catch {
    $failureMessage = $_.Exception.Message
} finally {
    $env:APP_VERSION_OVERRIDE = $previousAppVersionOverride
    if ($stepResults.Count -gt 0) {
        Write-Host "`nBackend verification summary:" -ForegroundColor White
        $stepResults | Format-Table -AutoSize | Out-Host
    }
}

if ($failureMessage) {
    Write-Host "Backend verification FAILED: $failureMessage" -ForegroundColor Red
    exit 1
}

Write-Host "Backend verification passed." -ForegroundColor Green
exit 0
