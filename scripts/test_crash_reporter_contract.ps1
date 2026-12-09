$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$controller = Get-Content (Join-Path $repoRoot "src\ControllerMeta.cpp") -Raw
$reporter = Get-Content (Join-Path $repoRoot "src\CrashReporter.cpp") -Raw
$workflow = Get-Content (Join-Path $repoRoot ".github\workflows\build.yml") -Raw

function Assert-Contract([bool]$condition, [string]$message) {
    if (-not $condition) {
        throw "Crash reporter contract failed: $message"
    }
}

$helperDispatch = $controller.IndexOf("CrashReporter::TryRunHandlerMode")
$updaterDispatch = $controller.IndexOf("TryRunUpdateInstallerMode")
$initialize = $controller.IndexOf("CrashReporter::Initialize")
$loggerInitialize = $controller.IndexOf("InitFileLogger")

Assert-Contract ($helperDispatch -ge 0 -and $helperDispatch -lt $updaterDispatch) `
    "helper mode must run before normal application modes"
Assert-Contract ($initialize -ge 0 -and $initialize -lt $loggerInitialize) `
    "the reporter must start before file logging and worker initialization"
Assert-Contract ($reporter.Contains("WaitForMultipleObjects")) `
    "the helper must remain alive until crash, shutdown, or parent exit"
Assert-Contract ($reporter.Contains("pointersAddress") -and $reporter.Contains("TRUE};")) `
    "cross-process exception pointers must be passed with ClientPointers enabled"
Assert-Contract ($reporter.Contains("MiniDumpWithThreadInfo") -and $reporter.Contains("MiniDumpWithUnloadedModules")) `
    "the standard triage dump flags are required"
Assert-Contract (-not $reporter.Contains("MiniDumpWithFullMemory") -and
                 -not $reporter.Contains("MiniDumpWithPrivateReadWriteMemory") -and
                 -not $reporter.Contains("MiniDumpWithIndirectlyReferencedMemory")) `
    "privacy-sensitive memory flags must not be enabled by default"
Assert-Contract (-not $reporter.Contains("MessageBox") -and -not $reporter.Contains("ShowToast")) `
    "crash discovery must remain silent"
Assert-Contract ($workflow.Contains('ControllerMeta.pdb') -and $workflow.Contains('manifest.json')) `
    "CI must retain exact symbols and their manifest"

Write-Host "Crash reporter contract checks passed."
