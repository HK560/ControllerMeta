# run_logged_process.ps1
# 由 scripts/publish_steam.ps1 通过 Start-Job -FilePath 调用，用于运行一条外部命令：
#   - 把输出落到日志文件，供父进程轮询实现实时回显
#   - 把子进程退出码写入 ExitCodeFile；作业一结束父进程就能读到退出码
#
# 为什么单独成文件：
#   1. .NET 的 Process 输出回调运行在 ThreadPool 线程上，那里没有 PowerShell Runspace，
#      用 ScriptBlock 做回调会直接崩溃，所以改为独立 Runspace 里同步读取 stdout。
#   2. 作业里用 exit 返回退出码不会产生管道输出，因此退出码走文件而不是管道。

[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Launcher,
    [string]$ArgumentLine = '',
    [Parameter(Mandatory)][string]$LogPath,
    [Parameter(Mandatory)][string]$ExitCodeFile,
    [string]$WorkingDirectory = '',
    [string]$StdinText = ''
)

$ErrorActionPreference = 'Continue'

function Save-ExitCode([int]$Code) {
    [System.IO.File]::WriteAllText($ExitCodeFile, [string]$Code, [System.Text.UTF8Encoding]::new($false))
}

# 统一控制台代码页，让 MSBuild / pnpm 在重定向时也按 UTF-8 输出，避免日志乱码
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch { }

try {
    $WorkingDirectory = if ($WorkingDirectory) { (Resolve-Path $WorkingDirectory -ErrorAction Stop).Path } else { '' }
    # 相对路径在作业进程里的基准目录不可靠，统一解析成绝对路径
    if ($Launcher -notmatch '^[A-Za-z]:\\' -and $Launcher -notmatch '^\\\\') {
        $resolvedLauncher = Resolve-Path $Launcher -ErrorAction Stop
        $Launcher = $resolvedLauncher.Path
    }
} catch {
    Add-Content -Path $LogPath -Value ('[launcher] resolve failed: ' + $_.Exception.Message)
    Save-ExitCode 1
    return
}

if ([string]::IsNullOrEmpty($StdinText)) {
    # 无 stdin 场景：整条命令交给 cmd.exe 执行并重定向。
    # 不经过 PowerShell 管道，保留原生命令行语义（含 ^ 续行、进度行刷新等）。
    $redirect = '1>"' + $LogPath + '" 2>&1'
    $quotedLauncher = if ($Launcher -match '^".*"$') { $Launcher } else { '"' + $Launcher + '"' }
    $command = 'chcp 65001 >nul & ' + $quotedLauncher + ' ' + $ArgumentLine + ' ' + $redirect
    if ($WorkingDirectory) { Push-Location $WorkingDirectory }
    cmd.exe /d /c $command
    $code = $LASTEXITCODE
    if ($WorkingDirectory) { Pop-Location }
    Save-ExitCode $code
    return
}

# 有 stdin 场景（steamcmd 密码）：stderr 不重定向，避免 stdout/stderr 双管道互相阻塞；
# steamcmd 自己会把 stderr 转存到自己的 logs 目录，这里只关心 stdout。
$startInfo = New-Object System.Diagnostics.ProcessStartInfo
$startInfo.FileName = $Launcher
$startInfo.Arguments = $ArgumentLine
$startInfo.UseShellExecute = $false
$startInfo.RedirectStandardInput = $true
$startInfo.RedirectStandardOutput = $true
$startInfo.RedirectStandardError = $false
$startInfo.CreateNoWindow = $true
$startInfo.StandardOutputEncoding = [System.Text.Encoding]::UTF8
if ($WorkingDirectory) { $startInfo.WorkingDirectory = $WorkingDirectory }

$proc = New-Object System.Diagnostics.Process
$proc.StartInfo = $startInfo
try {
    [void]$proc.Start()
} catch {
    Add-Content -Path $LogPath -Value ('[launcher] failed to start: ' + $_.Exception.Message)
    Save-ExitCode 1
    return
}

try {
    $proc.StandardInput.Write($StdinText)
    $proc.StandardInput.Close()
} catch {
    Add-Content -Path $LogPath -Value ('[launcher] stdin closed early: ' + $_.Exception.Message)
}

# 逐行写入日志：父进程轮询该文件即可看到进度
$writer = [System.IO.File]::AppendText($LogPath)
try {
    while ($null -ne ($line = $proc.StandardOutput.ReadLine())) {
        $writer.WriteLine($line)
        $writer.Flush()
    }
} catch {
    # 子进程提前退出导致的断管属正常情况
} finally {
    $writer.Dispose()
}

$proc.WaitForExit()
Save-ExitCode ([int]$proc.ExitCode)

