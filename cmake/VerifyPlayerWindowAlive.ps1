# Test-only helper: verify a Release/no-hook Player through a *real* window close.
#
# The Player opens its D-16 error/Empty window with the normal desktop video driver. This helper
# waits for the actual top-level window, records its title, sends a real WM_CLOSE (CloseMainWindow,
# then PostMessage as fallback), waits for the process to end through its own close path, and reads
# the product exit code. It never uses a Kill exit code as evidence: if the window does not close
# normally the probe fails (or reports exit 2 when no window/display is available).
#
# This file must stay pure ASCII and compatible with Windows PowerShell 5.1: PowerShell 5.1 reads a
# BOM-less script as ANSI, so any non-ASCII byte would break parsing. The the no-resources marker title check is
# built from code points below, never from literal non-ASCII text.
param(
    [Parameter(Mandatory = $true)][string]$Player,
    [Parameter(Mandatory = $true)][ValidateSet('chart', 'project', 'empty')][string]$Mode,
    [string]$Target = '',
    [string]$ExpectedCode = '',
    [int]$WindowWaitMilliseconds = 10000,
    [int]$CloseWaitMilliseconds = 15000
)

$ErrorActionPreference = 'Stop'

# U+65E0 U+8D44 U+6E90 = the three characters shown by the Empty window title.
$noResources = [string]::Concat([char]0x65E0, [char]0x8D44, [char]0x6E90)

Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class Win32WindowProbe {
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetWindowText(IntPtr hWnd, StringBuilder text, int count);
    [DllImport("user32.dll")]
    public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
}
'@

if (-not (Test-Path -LiteralPath $Player)) {
    Write-Error "Player executable not found: $Player"
    exit 1
}

$startInfo = New-Object System.Diagnostics.ProcessStartInfo
$startInfo.FileName = $Player
$startInfo.UseShellExecute = $false
$startInfo.CreateNoWindow = $true
$startInfo.RedirectStandardOutput = $true
$startInfo.RedirectStandardError = $true
# ArgumentList is .NET Core only; Windows PowerShell 5.1 needs the Arguments string.
if ($Mode -eq 'chart') {
    $startInfo.Arguments = '--chart "' + $Target + '"'
} elseif ($Mode -eq 'project') {
    $startInfo.Arguments = '--project "' + $Target + '"'
}

$process = [System.Diagnostics.Process]::Start($startInfo)
$stdoutTask = $process.StandardOutput.ReadToEndAsync()
$stderrTask = $process.StandardError.ReadToEndAsync()

function Stop-ProbeProcess {
    if (-not $process.HasExited) {
        $process.Kill()
        $process.WaitForExit()
    }
}

# Wait for the real top-level window to appear.
$windowHandle = [IntPtr]::Zero
$waitSteps = [Math]::Ceiling($WindowWaitMilliseconds / 250)
for ($step = 0; $step -lt $waitSteps; $step++) {
    if ($process.HasExited) {
        Write-Error "The Player exited before its window was observed (exit $($process.ExitCode))"
        exit 1
    }
    $process.Refresh()
    if ($process.MainWindowHandle -ne [IntPtr]::Zero) {
        $windowHandle = $process.MainWindowHandle
        break
    }
    Start-Sleep -Milliseconds 250
}
if ($windowHandle -eq [IntPtr]::Zero) {
    Stop-ProbeProcess
    $earlyErr = $stderrTask.Result
    Write-Output "no_window_handle=1 stderr_tail=$($earlyErr.Trim())"
    exit 2
}

$titleBuilder = New-Object System.Text.StringBuilder 512
[void][Win32WindowProbe]::GetWindowText($windowHandle, $titleBuilder, 512)
$windowTitle = $titleBuilder.ToString()

# Send the real close signal; wait for the Player's own close path to finish.
$closeSent = $process.CloseMainWindow()
if (-not $closeSent) {
    $closeSent = [Win32WindowProbe]::PostMessage($windowHandle, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
}
if (-not $closeSent) {
    Stop-ProbeProcess
    Write-Error "Could not send a real WM_CLOSE to the Player window."
    exit 1
}
if (-not $process.WaitForExit($CloseWaitMilliseconds)) {
    Stop-ProbeProcess
    Write-Error "The Player did not end within $CloseWaitMilliseconds ms after a real WM_CLOSE; refusing a Kill-code pass."
    exit 1
}
$realExitCode = $process.ExitCode
$stdout = $stdoutTask.Result
$stderr = $stderrTask.Result

if ($Mode -eq 'empty') {
    if (-not $windowTitle.Contains($noResources)) {
        Write-Error "The Empty window title did not contain the no-resources marker: '$windowTitle'"
        exit 1
    }
    if ($realExitCode -ne 0) {
        Write-Error "The Empty window closed with $realExitCode; a normal close must be 0."
        exit 1
    }
} else {
    if ($windowTitle -notmatch '^Cuexis Player .* - .+') {
        Write-Error "The error window title does not carry the short reason: '$windowTitle'"
        exit 1
    }
    if ($titleBuilder.Length -le 0) {
        Write-Error "The error window has no title."
        exit 1
    }
    if ($realExitCode -eq 0) {
        Write-Error "The error window closed with 0; an unresolved failure must be non-zero."
        exit 1
    }
    if ($ExpectedCode -ne '' -and $stderr -notmatch [regex]::Escape($ExpectedCode)) {
        Write-Error "The Player stderr did not contain '$ExpectedCode': $stderr"
        exit 1
    }
}

Write-Output ("window_title={0} real_exit_code={1} closed_by=WM_CLOSE window_handle=1" -f $windowTitle, $realExitCode)
exit 0
