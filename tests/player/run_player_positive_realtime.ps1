param(
    [Parameter(Mandatory = $true)][string]$Player,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$Case,
    [Parameter(Mandatory = $true)][string]$LogPath
)

$ErrorActionPreference = 'Stop'
trap { Write-Output "SCRIPT ERROR: $($_.Exception.Message)"; Write-Output $_.ScriptStackTrace; Get-Process cuexis_player -ErrorAction SilentlyContinue | Stop-Process -Force; exit 1 }

function Read-Log {
    if (-not (Test-Path -LiteralPath $LogPath)) { return '' }
    try {
        $value = Get-Content -LiteralPath $LogPath -Raw -ErrorAction Stop
        if ($null -eq $value) { return '' }
        return [string]$value
    } catch { return '' }
}

function Stop-ProcessTree {
    if ($null -eq $process) { return }
    try {
        if (-not $process.HasExited) {
            & taskkill.exe /PID $process.Id /T /F *> $null
        }
    } catch { }
}

function Stop-With-Failure([string]$Message) {
    Stop-ProcessTree
    $text = Read-Log
    Write-Output "FAILED: $Message"
    if ($text) { Write-Output '----- player log tail -----'; Write-Output ($text.Substring([Math]::Max(0, $text.Length - 4000))) }
    exit 1
}

$hooks = @{
    stop_quit           = @{ S = '40'; R = $null; Escape = '100'; CloseFail = $null }
    quit_only           = @{ S = $null; R = $null; Escape = '200'; CloseFail = $null }
    stop_retry_ignored  = @{ S = '40'; R = '80'; Escape = '100'; CloseFail = $null }
    close_failure       = @{ S = $null; R = $null; Escape = '200'; CloseFail = '1' }
}[$Case]
if ($null -eq $hooks) { Stop-With-Failure "unknown case $Case" }

foreach ($name in @('CUEXIS_PLAYER_TEST_PRESS_S_AFTER_FRAMES',
                    'CUEXIS_PLAYER_TEST_PRESS_R_AFTER_FRAMES',
                    'CUEXIS_PLAYER_TEST_PRESS_ESCAPE_AFTER_FRAMES')) {
    Remove-Item Env:$name -ErrorAction SilentlyContinue
}
if ($hooks.S) { $env:CUEXIS_PLAYER_TEST_PRESS_S_AFTER_FRAMES = $hooks.S }
if ($hooks.R) { $env:CUEXIS_PLAYER_TEST_PRESS_R_AFTER_FRAMES = $hooks.R }
if ($hooks.Escape) { $env:CUEXIS_PLAYER_TEST_PRESS_ESCAPE_AFTER_FRAMES = $hooks.Escape }
$stopExpected = $Case -in @('stop_quit', 'stop_retry_ignored')
Remove-Item Env:CUEXIS_PLAYER_TEST_STOP_HOLD_MS -ErrorAction SilentlyContinue
if ($stopExpected) { $env:CUEXIS_PLAYER_TEST_STOP_HOLD_MS = '10' }
Remove-Item Env:CUEXIS_PLAYER_TEST_CLOSE_FAIL -ErrorAction SilentlyContinue
if ($hooks.CloseFail) { $env:CUEXIS_PLAYER_TEST_CLOSE_FAIL = $hooks.CloseFail }

$arguments = @(
    '--mode', 'chart',
    '--cxc', (Join-Path $Fixture 'candidate.cxc'),
    '--candidate-entry', 'assets/charts/aa-main.cuexis.chart.json.capsule.5',
    '--execution-test-only',
    '--gameplay-configuration', (Join-Path $Fixture 'gameplay-configuration.json'),
    '--gameplay-config-budget', '131072,64,8192,16384,8192',
    '--gameplay-packed', (Join-Path $Fixture 'gameplay-packed.capsule.5')
)

$quoted = $arguments | ForEach-Object {
    if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ }
}
$wrapperPath = $LogPath + '.cmd'
# A failed run must never leave stale output for the next attempt (and a leftover player process
# must not be able to append to it): clear the three files before launching the wrapper.
Remove-Item -LiteralPath $LogPath, ($LogPath + '.err'), $wrapperPath -Force -ErrorAction SilentlyContinue
$wrapper = (@('@echo off',
    ('"' + $Player + '" ' + ($quoted -join ' ') +
     ' > "' + $LogPath + '" 2> "' + $LogPath + '.err"'),
    'exit /b %ERRORLEVEL%') -join "`r`n") + "`r`n"
Set-Content -LiteralPath $wrapperPath -Value $wrapper -Encoding ASCII
$psi = [System.Diagnostics.ProcessStartInfo]::new()
$psi.FileName = 'cmd.exe'
$psi.UseShellExecute = $false
$psi.CreateNoWindow = $true
$psi.Arguments = '/c "' + $wrapperPath + '"'
$process = [System.Diagnostics.Process]::Start($psi)
$deadline = [DateTime]::UtcNow.AddSeconds(40)
$stopExpected = $Case -in @('stop_quit', 'stop_retry_ignored')
$stopSeen = $false
while (-not $process.HasExited -and [DateTime]::UtcNow -lt $deadline) {
    $text = Read-Log
    if ($text.Contains('player.failure')) { break }
    if ($stopExpected -and $text.Contains('player.execution.stop')) { $stopSeen = $true; break }
    if (-not $stopExpected) { $stopSeen = $true; break }
    Start-Sleep -Milliseconds 20
}
if (-not $process.HasExited -and $stopExpected -and -not $stopSeen) {
    Stop-ProcessTree
    Stop-With-Failure 'Stop marker was not observed before timeout'
}
if ($stopExpected) {
    # The window must stay open after Stop: the process is alive until the later Quit.
    Start-Sleep -Milliseconds 60
    $alive = Get-Process -Id $process.Id -ErrorAction SilentlyContinue
    if ($null -eq $alive) {
        $process.Refresh()
        Stop-With-Failure ("process exited after Stop, before explicit Quit (HasExited=" +
            $process.HasExited + " ExitCode=" + $process.ExitCode + " PID=" + $process.Id + ")")
    }
}
if (-not $process.WaitForExit(40000)) {
    Stop-ProcessTree
    Stop-With-Failure 'player did not exit within the timeout'
}
$exitCode = $process.ExitCode
$text = Read-Log
$stopCount = ([regex]::Matches($text, 'player\.execution\.stop')).Count
$completedCount = ([regex]::Matches($text, 'player\.run\.completed')).Count
if ([string]::IsNullOrEmpty($text)) { Stop-With-Failure "player log is empty (exit=$exitCode)" }

if ($Case -eq 'close_failure') {
    if ($exitCode -eq 0) { Stop-With-Failure 'D-16 close failure returned exit 0' }
    if (-not $text.Contains('player.failure')) { Stop-With-Failure 'D-16 close failure did not surface player.failure' }
    if ($text.Contains('Video driver: dummy')) { Write-Output 'skipped (no usable display)'; exit 0 }
    Write-Output "PASS close_failure exit=$exitCode stop=$stopCount completed=$completedCount"
    exit 0
}

if ($exitCode -ne 0) { Stop-With-Failure "player exited $exitCode, expected 0" }
if ($text.Contains('player.failure')) { Stop-With-Failure 'player reported player.failure' }
if ($stopExpected -and $stopCount -ne 1) { Stop-With-Failure "Stop count $stopCount, expected 1" }
if ($stopExpected -and $completedCount -ne 1) { Stop-With-Failure "CompletedRun count $completedCount, expected 1" }
if ($Case -eq 'quit_only') {
    if ($stopCount -ne 0) { Stop-With-Failure "Quit-only run sealed $stopCount Stop(s)" }
    if ($completedCount -ne 0) { Stop-With-Failure "Quit-only run delivered $completedCount CompletedRun(s)" }
}
Write-Output "PASS $Case exit=0 stop=$stopCount completed=$completedCount"
exit 0
