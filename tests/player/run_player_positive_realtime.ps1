param(
    [Parameter(Mandatory = $true)][string]$Player,
    [Parameter(Mandatory = $true)][string]$Fixture,
    [Parameter(Mandatory = $true)][string]$Case,
    [Parameter(Mandatory = $true)][string]$LogPath
)

$ErrorActionPreference = 'Stop'
$process = $null
$script:temporaryCarrierDirectory = $null
$temporaryDirectory = $null
trap { Write-Output "SCRIPT ERROR: $($_.Exception.Message)"; Write-Output $_.ScriptStackTrace; Stop-ProcessTree; Remove-TemporaryCarrierDirectory; exit 1 }

function Read-Log {
    if (-not (Test-Path -LiteralPath $LogPath)) { return '' }
    try {
        $value = Get-Content -LiteralPath $LogPath -Raw -ErrorAction Stop
        if ($null -eq $value) { return '' }
        return [string]$value
    } catch { return '' }
}

function Get-Sha256Hex([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Get-CxcDirectoryCompiledSemanticIdentity {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$EntryPath
    )
    Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction Stop
    $archive = [System.IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $projectEntry = $archive.GetEntry('cuexis.project.json')
        if ($null -eq $projectEntry) {
            throw "CXC '$Path' does not contain cuexis.project.json"
        }
        $stream = $projectEntry.Open()
        try {
            $reader = [System.IO.StreamReader]::new($stream, [System.Text.Encoding]::UTF8, $true)
            try {
                $projectText = $reader.ReadToEnd()
            } finally {
                $reader.Dispose()
            }
        } finally {
            $stream.Dispose()
        }
        $project = $projectText | ConvertFrom-Json -Depth 100 -ErrorAction Stop
        $extensionProperty = $project.extensions.PSObject.Properties['cuexis.gameplay-entry.v2']
        if ($null -eq $extensionProperty) {
            throw "CXC '$Path' has no cuexis.gameplay-entry.v2 extension"
        }
        $directoryRows = @($extensionProperty.Value.entries)
        $hitRows = @($directoryRows | Where-Object { $_.path -ceq $EntryPath })
        if ($hitRows.Count -ne 1) {
            throw "CXC '$Path' has $($hitRows.Count) directory entries for '$EntryPath', expected 1"
        }
        $identity = [string]$hitRows[0].compiledSemanticIdentity
        if ($identity -cnotmatch '^[0-9a-f]{64}$') {
            throw "CXC '$Path' directory compiledSemanticIdentity is not a lowercase SHA-256 value"
        }
        return $identity
    } finally {
        $archive.Dispose()
    }
}

function New-ExclusiveTemporaryCarrierDirectory {
    $tempRoot = [System.IO.Path]::GetTempPath()
    for ($attempt = 0; $attempt -lt 32; ++$attempt) {
        $candidate = Join-Path $tempRoot ('cuexis-player-f506-' + [Guid]::NewGuid().ToString('N'))
        try {
            # Omit -Force: New-Item must fail rather than adopt an existing GUID path.
            $created = New-Item -ItemType Directory -Path $candidate -ErrorAction Stop
            if ($null -ne $created) { return $candidate }
        } catch {
            if (-not (Test-Path -LiteralPath $candidate)) { throw }
        }
    }
    throw 'Unable to create an exclusive temporary carrier directory'
}

function Stop-ProcessTree {
    if ($null -eq $process) { return }
    try {
        if (-not $process.HasExited) {
            & taskkill.exe /PID $process.Id /T /F *> $null
        }
    } catch { }
}

function Remove-TemporaryCarrierDirectory {
    if ([string]::IsNullOrEmpty($script:temporaryCarrierDirectory)) { return }
    $path = $script:temporaryCarrierDirectory
    $script:temporaryCarrierDirectory = $null
    try {
        $tempRoot = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath())
        $tempRoot = $tempRoot.TrimEnd([char[]]@('\', '/'))
        $resolved = [System.IO.Path]::GetFullPath($path).TrimEnd([char[]]@('\', '/'))
        $prefix = $tempRoot + [System.IO.Path]::DirectorySeparatorChar + 'cuexis-player-f506-'
        if ($resolved.Length -le $prefix.Length -or
            -not $resolved.StartsWith($prefix, [System.StringComparison]::OrdinalIgnoreCase) -or
            $resolved.IndexOf([System.IO.Path]::DirectorySeparatorChar, $prefix.Length) -ge 0) {
            return
        }
        if (Test-Path -LiteralPath $resolved -PathType Container) {
            foreach ($child in @(Get-ChildItem -LiteralPath $resolved -File -Force -ErrorAction SilentlyContinue)) {
                if ($null -ne $child -and $child.IsReadOnly) {
                    try { $child.IsReadOnly = $false } catch { }
                }
            }
            Remove-Item -LiteralPath $resolved -Recurse -Force -ErrorAction SilentlyContinue
        }
    } catch { }
}

function Stop-With-Failure([string]$Message) {
    Stop-ProcessTree
    $text = Read-Log
    Write-Output "FAILED: $Message"
    if ($text) { Write-Output '----- player log tail -----'; Write-Output ($text.Substring([Math]::Max(0, $text.Length - 4000))) }
    Remove-TemporaryCarrierDirectory
    exit 1
}

$hooks = @{
    stop_quit           = @{ S = '40'; R = $null; Escape = '100'; CloseFail = $null }
    quit_only           = @{ S = $null; R = $null; Escape = '200'; CloseFail = $null }
    silent_natural      = @{ NaturalQuit = $true }
    stop_retry_ignored  = @{ S = '40'; R = '80'; Escape = '100'; CloseFail = $null }
    retry_stop          = @{ S = '80'; R = '40'; Escape = '100'; CloseFail = $null }
    retry_cxc_entry     = @{ S = '80'; R = '40'; Escape = '100'; OmitGameplayPacked = $true }
    retry_reload        = @{ R = '40'; F5 = '80'; Escape = '120' }
    # F506 offsets are frames after the test-only readiness marker opens the input gate.
    f506_retry_reload_source_swap = @{ R = '120'; F5 = '200'; Escape = '280' }
    f506_delayed_source_swap = @{ R = '120'; F5 = '200'; Escape = '280'; SwapDelayMs = 3500 }
    reload_close_failure = @{ R = '40'; F5 = '80'; Escape = '200'; CloseFail = '1' }
    close_failure       = @{ S = $null; R = $null; Escape = '200'; CloseFail = '1' }
    close_budget_exhausted = @{ S = $null; R = $null; Escape = '200'; CloseFail = '2' }
    frozen_resume       = @{ FrozenResume = '1' }
    audio_wait_unbounded_retry = @{ WaitMs = '0'; WaitAction = '1' }
    audio_wait_unbounded_quit  = @{ WaitMs = '0'; WaitAction = '3' }
    audio_wait_short_retry     = @{ WaitMs = '150'; WaitAction = '1' }
    audio_wait_short_quit      = @{ WaitMs = '150'; WaitAction = '2' }
    audio_wait_long_retry      = @{ WaitMs = '2000'; WaitAction = '1' }
    audio_wait_long_quit       = @{ WaitMs = '2000'; WaitAction = '2' }
}[$Case]
if ($null -eq $hooks) { Stop-With-Failure "unknown case $Case" }

foreach ($name in @('CUEXIS_PLAYER_TEST_AUDIO_WAIT_MS',
                    'CUEXIS_PLAYER_TEST_AUDIO_WAIT_ACTION',
                    'CUEXIS_PLAYER_TEST_AUDIO_TRACK',
                    'CUEXIS_PLAYER_TEST_PRESS_S_AFTER_FRAMES',
                    'CUEXIS_PLAYER_TEST_PRESS_R_AFTER_FRAMES',
                    'CUEXIS_PLAYER_TEST_PRESS_F5_AFTER_FRAMES',
                    'CUEXIS_PLAYER_TEST_PRESS_ESCAPE_AFTER_FRAMES',
                    'CUEXIS_PLAYER_TEST_NATURAL_QUIT_FILE',
                    'CUEXIS_PLAYER_TEST_F506_READY_FILE')) {
    Remove-Item Env:$name -ErrorAction SilentlyContinue
}
if ($hooks.WaitAction) {
    $env:CUEXIS_PLAYER_TEST_AUDIO_WAIT_MS = $hooks.WaitMs
    $env:CUEXIS_PLAYER_TEST_AUDIO_WAIT_ACTION = $hooks.WaitAction
    $env:CUEXIS_PLAYER_TEST_AUDIO_TRACK = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../../assets/projects/stage1d_project/assets/audio/main.wav')).Path
    $env:SDL_AUDIO_DRIVER = 'dummy'
}
if ($hooks.S) { $env:CUEXIS_PLAYER_TEST_PRESS_S_AFTER_FRAMES = $hooks.S }
if ($hooks.R) { $env:CUEXIS_PLAYER_TEST_PRESS_R_AFTER_FRAMES = $hooks.R }
if ($hooks.F5) { $env:CUEXIS_PLAYER_TEST_PRESS_F5_AFTER_FRAMES = $hooks.F5 }
if ($hooks.Escape) { $env:CUEXIS_PLAYER_TEST_PRESS_ESCAPE_AFTER_FRAMES = $hooks.Escape }
if ($hooks.NaturalQuit) {
    $quitMarker = "$LogPath.$([Guid]::NewGuid().ToString('N')).quit"
    $env:CUEXIS_PLAYER_TEST_NATURAL_QUIT_FILE = [System.IO.Path]::GetFullPath($quitMarker)
}
$stopExpected = $Case -in @('stop_quit', 'stop_retry_ignored', 'retry_stop', 'retry_cxc_entry')
Remove-Item Env:CUEXIS_PLAYER_TEST_STOP_HOLD_MS -ErrorAction SilentlyContinue
if ($stopExpected) { $env:CUEXIS_PLAYER_TEST_STOP_HOLD_MS = '10' }
Remove-Item Env:CUEXIS_PLAYER_TEST_CLOSE_FAIL -ErrorAction SilentlyContinue
if ($hooks.CloseFail) { $env:CUEXIS_PLAYER_TEST_CLOSE_FAIL = $hooks.CloseFail }
Remove-Item Env:CUEXIS_PLAYER_TEST_FROZEN_RESUME -ErrorAction SilentlyContinue
if ($hooks.FrozenResume) { $env:CUEXIS_PLAYER_TEST_FROZEN_RESUME = $hooks.FrozenResume }

$configurationName = if ($Case -eq 'frozen_resume') { 'frozen-resume-configuration.json' }
                     else { 'gameplay-configuration.json' }
$candidateEntryPath = 'assets/charts/aa-main.cuexis.chart.json.capsule.5'
$isF506SourceSwap = $Case -in @('f506_retry_reload_source_swap', 'f506_delayed_source_swap')
$candidateFixturePath = Join-Path $Fixture 'candidate.cxc'
$carrierPath = $candidateFixturePath
$f506OriginalCarrierSha = $null
$f506ReplacementCarrierSha = $null
$f506OriginalSemanticIdentity = $null
$f506ReplacementSemanticIdentity = $null
# Paired fixture SHA-256 and CXC directory compiledSemanticIdentity constants for A/B.
$f506ExpectedOriginalCarrierSha = '76d167c2693b70665aa686ecc1e2c9ca03ffbf6b8cc62c2d548fed4b32927d8e'
$f506ExpectedReplacementCarrierSha = 'dd0d2dbf9ed6411e078bdf9196e05cee0fd8d01b8cc211aba60e5c03b0a94ef4'
$f506ExpectedOriginalSemanticIdentity = '101247afb9aba6b3184a6fdb86e3bc84d79127c13006da1d73288c6d419491bb'
$f506ExpectedReplacementSemanticIdentity = 'bc36f41e0408886f5417327a28a43544b0c1ac08c91b12c4d5d7090386de0fb5'
$f506ReplacementSource = $null
$f506CarrierBackupPath = $null
$f506ReadyMarkerPath = $null
$f506SwapVerified = $false
$f506GatePublished = $false
if ($isF506SourceSwap) {
    $replacementFixturePath = Join-Path $Fixture 'candidate-b.cxc'
    if (-not (Test-Path -LiteralPath $candidateFixturePath -PathType Leaf)) {
        Stop-With-Failure "F506 requires fixture $candidateFixturePath"
    }
    if (-not (Test-Path -LiteralPath $replacementFixturePath -PathType Leaf)) {
        Stop-With-Failure "F506 requires generated replacement fixture $replacementFixturePath"
    }
    $f506OriginalCarrierSha = Get-Sha256Hex $candidateFixturePath
    $f506ReplacementCarrierSha = Get-Sha256Hex $replacementFixturePath
    if ($f506OriginalCarrierSha -cne $f506ExpectedOriginalCarrierSha) {
        Stop-With-Failure "F506 candidate.cxc SHA-256 $f506OriginalCarrierSha did not match expected $f506ExpectedOriginalCarrierSha"
    }
    if ($f506ReplacementCarrierSha -cne $f506ExpectedReplacementCarrierSha) {
        Stop-With-Failure "F506 candidate-b.cxc SHA-256 $f506ReplacementCarrierSha did not match expected $f506ExpectedReplacementCarrierSha"
    }
    if ($f506OriginalCarrierSha -ceq $f506ReplacementCarrierSha) {
        Stop-With-Failure 'F506 candidate.cxc and candidate-b.cxc must differ'
    }
    $f506OriginalSemanticIdentity = Get-CxcDirectoryCompiledSemanticIdentity $candidateFixturePath $candidateEntryPath
    $f506ReplacementSemanticIdentity = Get-CxcDirectoryCompiledSemanticIdentity $replacementFixturePath $candidateEntryPath
    if ($f506OriginalSemanticIdentity -cne $f506ExpectedOriginalSemanticIdentity) {
        Stop-With-Failure "F506 candidate.cxc directory compiledSemanticIdentity $f506OriginalSemanticIdentity did not match expected $f506ExpectedOriginalSemanticIdentity"
    }
    if ($f506ReplacementSemanticIdentity -cne $f506ExpectedReplacementSemanticIdentity) {
        Stop-With-Failure "F506 candidate-b.cxc directory compiledSemanticIdentity $f506ReplacementSemanticIdentity did not match expected $f506ExpectedReplacementSemanticIdentity"
    }
    if ($f506OriginalSemanticIdentity -ceq $f506ReplacementSemanticIdentity) {
        Stop-With-Failure 'F506 candidate.cxc and candidate-b.cxc compiled semantic identities must differ'
    }
    $f506ReplacementSource = $replacementFixturePath
    $script:temporaryCarrierDirectory = New-ExclusiveTemporaryCarrierDirectory
    $temporaryDirectory = $script:temporaryCarrierDirectory
    $carrierPath = Join-Path $temporaryDirectory 'candidate.cxc'
    $carrierFullPath = [System.IO.Path]::GetFullPath($carrierPath)
    $temporaryDirectoryFullPath = [System.IO.Path]::GetFullPath($temporaryDirectory).TrimEnd([char[]]@('\', '/'))
    if (-not $carrierFullPath.StartsWith(
            $temporaryDirectoryFullPath + [System.IO.Path]::DirectorySeparatorChar,
            [System.StringComparison]::OrdinalIgnoreCase)) {
        Stop-With-Failure 'F506 --cxc path is not inside the exclusive temporary carrier directory'
    }
    [System.IO.File]::Copy($candidateFixturePath, $carrierPath, $false)
    if ((Get-Sha256Hex $carrierPath) -cne $f506OriginalCarrierSha) {
        Stop-With-Failure 'F506 temporary candidate copy does not match candidate A'
    }
    $f506CarrierBackupPath = Join-Path $temporaryDirectory 'candidate-a.backup.cxc'
    $f506ReadyMarkerPath = Join-Path $temporaryDirectory 'f506-ready.marker'
    $env:CUEXIS_PLAYER_TEST_F506_READY_FILE = $f506ReadyMarkerPath
}
$arguments = @(
    '--mode', 'chart',
    '--cxc', $carrierPath,
    '--candidate-entry', $candidateEntryPath,
    '--execution-test-only',
    '--gameplay-configuration', (Join-Path $Fixture $configurationName),
    '--gameplay-config-budget', '131072,64,8192,16384,8192'
)
if ($Case -eq 'frozen_resume') {
    # SDL_SCANCODE_D = 7. The existing compiled carrier declares this logical input.
    $arguments += @('--gameplay-key', '7:lane.one:domain.binding.one')
}
if (-not $hooks.OmitGameplayPacked) {
    $arguments += @('--gameplay-packed', (Join-Path $Fixture 'gameplay-packed.capsule.5'))
}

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
if ($isF506SourceSwap) {
    $startupPattern = 'player\.execution\.source[^\r\n]*\bphase=startup\b[^\r\n]*\bcontentIdentity=[0-9a-f]{64}\b[^\r\n]*\blogicalReads=\d+\b'
    $swapDeadline = [DateTime]::UtcNow.AddSeconds(40)
    $startupObserved = $false
    while (-not $process.HasExited -and [DateTime]::UtcNow -lt $swapDeadline) {
        $text = Read-Log
        if ($text.Contains('Video driver: dummy')) { break }
        if ($text.Contains('player.failure')) { break }
        if ([regex]::IsMatch($text, $startupPattern)) {
            $startupObserved = $true
            break
        }
        Start-Sleep -Milliseconds 20
    }
    if (-not $startupObserved) {
        $text = Read-Log
        if ($text.Contains('Video driver: dummy')) {
            if (-not $process.HasExited) {
                Stop-ProcessTree
                try { $null = $process.WaitForExit(5000) } catch { }
            }
            Remove-TemporaryCarrierDirectory
            Write-Output 'skipped (no usable display)'
            exit 0
        }
        if ($text.Contains('player.failure')) {
            Stop-With-Failure 'F506 player reported player.failure before the startup source marker'
        }
        if ($process.HasExited) {
            $process.Refresh()
            Stop-With-Failure "F506 startup source was not observed before exit (exit=$($process.ExitCode))"
        }
        Stop-With-Failure 'F506 startup source marker was not observed within 40s'
    }
    if ($process.HasExited) {
        $process.Refresh()
        Stop-With-Failure "F506 process exited before the carrier swap (exit=$($process.ExitCode))"
    }
    # Keep the external handshake pending beyond the silent fixture's natural end.
    if ($hooks.SwapDelayMs) { Start-Sleep -Milliseconds $hooks.SwapDelayMs }
    $stagedReplacementPath = Join-Path $temporaryDirectory 'candidate-b.staged.cxc'
    [System.IO.File]::Copy($f506ReplacementSource, $stagedReplacementPath, $false)
    if ((Get-Sha256Hex $stagedReplacementPath) -cne $f506ReplacementCarrierSha) {
        Stop-With-Failure 'F506 staged candidate B copy does not match candidate-b.cxc'
    }
    try {
        [System.IO.File]::Replace($stagedReplacementPath, $carrierPath, $f506CarrierBackupPath)
    } catch {
        Stop-With-Failure "F506 could not replace the temporary carrier with B: $($_.Exception.Message)"
    }
    if ((Get-Sha256Hex $carrierPath) -cne $f506ReplacementCarrierSha) {
        Stop-With-Failure 'F506 temporary carrier content is not candidate B after replacement'
    }
    if ((Get-Sha256Hex $f506CarrierBackupPath) -cne $f506OriginalCarrierSha) {
        Stop-With-Failure 'F506 replacement backup does not contain original candidate A'
    }
    $replacedSemanticIdentity = Get-CxcDirectoryCompiledSemanticIdentity $carrierPath $candidateEntryPath
    if ($replacedSemanticIdentity -cne $f506ReplacementSemanticIdentity -or
        $replacedSemanticIdentity -cne $f506ExpectedReplacementSemanticIdentity) {
        Stop-With-Failure 'F506 temporary carrier directory compiledSemanticIdentity is not candidate B'
    }
    $f506SwapVerified = $true
    $textAfterSwap = Read-Log
    if ($textAfterSwap -match 'player\.execution\.(?:retry|reload)\b') {
        Stop-With-Failure 'F506 Retry or Reload was published before the temporary carrier swap completed'
    }
    # Publish the read-only marker only after the swap, hashes, and B identity are verified. The
    # Player test hook holds R/F5/Escape until this file appears.
    $stagedReadyMarkerPath = Join-Path $temporaryDirectory 'f506-ready.staged.marker'
    try {
        [System.IO.File]::WriteAllText($stagedReadyMarkerPath, "F506 carrier swap verified`n",
            [System.Text.UTF8Encoding]::new($false))
        [System.IO.File]::SetAttributes($stagedReadyMarkerPath, [System.IO.FileAttributes]::ReadOnly)
        [System.IO.File]::Move($stagedReadyMarkerPath, $f506ReadyMarkerPath)
    } catch {
        Stop-With-Failure "F506 could not publish the read-only readiness marker: $($_.Exception.Message)"
    }
    $readyMarkerInfo = [System.IO.FileInfo]::new($f506ReadyMarkerPath)
    if (-not $readyMarkerInfo.Exists) {
        Stop-With-Failure 'F506 readiness marker was not published'
    }
    if (($readyMarkerInfo.Attributes -band [System.IO.FileAttributes]::ReadOnly) -eq 0) {
        Stop-With-Failure 'F506 readiness marker is not read-only'
    }
    $f506GatePublished = $true
}
$deadline = [DateTime]::UtcNow.AddSeconds(40)
$stopSeen = $false
$naturalExpected = $Case -eq 'silent_natural'
while (-not $process.HasExited -and [DateTime]::UtcNow -lt $deadline) {
    $text = Read-Log
    if ($text.Contains('player.failure')) { break }
    if ($naturalExpected) {
        if ($text.Contains('player.lifecycle.natural_end')) { break }
        Start-Sleep -Milliseconds 20
        continue
    }
    if ($stopExpected -and $text.Contains('player.execution.stop')) { $stopSeen = $true; break }
    if (-not $stopExpected) { $stopSeen = $true; break }
    Start-Sleep -Milliseconds 20
}
if (-not $process.HasExited -and $stopExpected -and -not $stopSeen) {
    Stop-ProcessTree
    Stop-With-Failure 'Stop marker was not observed before timeout'
}
if ($stopExpected -or $naturalExpected) {
    if ($naturalExpected -and -not $text.Contains('player.lifecycle.natural_end')) {
        Stop-With-Failure 'Natural end was not observed before explicit Quit'
    }
    # Both kinds of run termination leave the window open until the later explicit Quit.
    Start-Sleep -Milliseconds 60
    $alive = Get-Process -Id $process.Id -ErrorAction SilentlyContinue
    if ($null -eq $alive) {
        $process.Refresh()
        Stop-With-Failure ("process exited before explicit Quit (HasExited=" +
            $process.HasExited + " ExitCode=" + $process.ExitCode + " PID=" + $process.Id + ")")
    }
}
if ($naturalExpected) { [System.IO.File]::WriteAllText($quitMarker, "Escape`n") }
# For persistent cleanup failure, this also bounds emergency host destruction and worker joins.
try { $exited = $process.WaitForExit(40000) }
finally { if ($naturalExpected) { Remove-Item -LiteralPath $quitMarker -ErrorAction SilentlyContinue } }
if (-not $exited) {
    Stop-ProcessTree
    Stop-With-Failure 'player did not exit within the timeout'
}
$exitCode = $process.ExitCode
$text = Read-Log
$stopCount = ([regex]::Matches($text, 'player\.execution\.stop')).Count
$completedCount = ([regex]::Matches($text, 'player\.run\.completed')).Count
if ([string]::IsNullOrEmpty($text)) { Stop-With-Failure "player log is empty (exit=$exitCode)" }
Remove-TemporaryCarrierDirectory

if ($Case -in @('close_failure', 'close_budget_exhausted', 'reload_close_failure')) {
    if ($text.Contains('Video driver: dummy')) { Write-Output 'skipped (no usable display)'; exit 0 }
    if ($exitCode -ne 1) { Stop-With-Failure "D-16 close failure returned exit $exitCode, expected 1" }
    if ($stopCount -ne 0 -or $completedCount -ne 0) {
        Stop-With-Failure "D-16 Quit sealed $stopCount Stop(s) and delivered $completedCount CompletedRun(s)"
    }
    $diagnostic = [regex]::Match($text, 'player\.realtime\.exit_predicate[^\r\n]*closeAttempts=(\d+) firstClose=(\S+)')
    if (-not $diagnostic.Success) { Stop-With-Failure 'D-16 close attempt diagnostic is missing' }
    $closeAttempts = [int]$diagnostic.Groups[1].Value
    $firstClose = $diagnostic.Groups[2].Value
    if ($Case -in @('close_failure', 'reload_close_failure')) {
        if ($Case -eq 'reload_close_failure' -and
            ($text -notmatch '(?s)player\.execution\.retry[^\r\n]*runEpoch=1->2.*?player\.realtime\.exit_predicate[^\r\n]*reason=reload elapsedUs=\d+ rendererCloseUs=\d+\b' -or
             $text -match 'player\.execution\.reload\b|phase=reload\b')) {
            Stop-With-Failure 'Expected Retry followed by failed F5 close, without publication of a replacement run'
        }
        if ($closeAttempts -ne 2 -or $firstClose -cne 'player.realtime.close_cleanup_injected' -or
            $text -notmatch 'player\.failure[^\r\n]*Realtime owner exited with a Failed run') {
            Stop-With-Failure "D-16 Close must recover on attempt 2 and report the first cleanup failure (attempts=$closeAttempts, first=$firstClose)"
        }
    } elseif ($closeAttempts -ne 64 -or $firstClose -cne 'player.realtime.close_cleanup_persistent' -or
              $text -notmatch 'player\.failure[^\r\n]*player\.realtime\.close_cleanup_persistent') {
        Stop-With-Failure "D-16 budget exhaustion did not return the injected error (attempts=$closeAttempts, first=$firstClose)"
    }
    Write-Output "PASS $Case exit=$exitCode closeAttempts=$closeAttempts firstClose=$firstClose stop=$stopCount completed=$completedCount"
    exit 0
}

if ($hooks.WaitAction) {
    if ($text.Contains('Video driver: dummy')) { Write-Output 'skipped (no usable display)'; exit 0 }
    if ($exitCode -ne 0 -or $text.Contains('player.failure') -or $stopCount -ne 0 -or $completedCount -ne 0) {
        Stop-With-Failure "Audio wait failed (exit=$exitCode stop=$stopCount completed=$completedCount)"
    }
    $pending = [regex]::Match($text, 'player\.execution\.wait_input[^\r\n]*job=(\d+) elapsedUs=(\d+) epoch=(\d+)')
    if (-not $pending.Success -or [long]$pending.Groups[2].Value -le 500000) {
        Stop-With-Failure 'SDL injection did not occur on the original fence after 500 ms'
    }
    $job = $pending.Groups[1].Value
    $epoch = [uint64]$pending.Groups[3].Value
    $quit = $hooks.WaitAction -ne '1'
    $expected = @()
    if ($hooks.WaitAction -eq '3') {
        $expected += 'player\.execution\.visual_retry_sampled\b'
        $expected += "player\.execution\.visual_retry_wait[^\r\n]*Discarded old Space before waiting job=$job\b"
        if ($text -match 'player\.execution\.(visual_retry_restored|control[^\r\n]*(Paused at cut=|Resumed segment=))') {
            Stop-With-Failure 'Quit during the first Pause fence published a completed transition'
        }
    }
    if ($hooks.WaitMs -eq '150') {
        $expected += "player\.execution\.wait_timeout[^\r\n]*job=$job\b"
    } elseif ($text.Contains('player.execution.wait_timeout')) {
        Stop-With-Failure 'Unexpected Player wait timeout'
    }
    $expected += "player\.execution\.wait_input[^\r\n]*job=$job\b"
    $expected += "player\.execution\.wait_retry[^\r\n]*job=$job\b"
    if ($quit) { $expected += "player\.execution\.wait_quit[^\r\n]*job=$job\b" }
    $expected += "player\.execution\.wait_ack[^\r\n]*job=$job\b"
    if (-not $quit) {
        $expected += 'player\.execution\.control[^\r\n]*Paused at cut='
        $expected += "player\.execution\.retry[^\r\n]*runEpoch=$epoch->$($epoch + 1)\b"
    }
    $previous = -1
    foreach ($marker in $expected) {
        $hits = [regex]::Matches($text, $marker)
        if ($hits.Count -ne 1 -or $hits[0].Index -le $previous) {
            Stop-With-Failure "Expected exactly one ordered audio-wait marker matching $marker"
        }
        $previous = $hits[0].Index
    }
    if ([regex]::Matches($text, 'player\.execution\.retry\b').Count -ne [int](-not $quit)) {
        Stop-With-Failure 'Duplicate or premature Retry publication'
    }
    Write-Output "PASS $Case AudioWorker job=$job epoch=$epoch received input before ACK"
    exit 0
}

if ($Case -eq 'frozen_resume') {
    if ($text.Contains('Video driver: dummy')) { Write-Output 'skipped (no usable display)'; exit 0 }
    if ($exitCode -ne 0 -or $text.Contains('player.failure') -or $stopCount -ne 0 -or $completedCount -ne 0) {
        Stop-With-Failure "D-14 window run failed (exit=$exitCode stop=$stopCount completed=$completedCount)"
    }
    $expected = @(
        'player\.execution\.visual_resume_wait[^\r\n]*Space rejected',
        'player\.execution\.visual_frozen_present[^\r\n]*Same-run frozen redraw presented',
        'player\.execution\.control[^\r\n]*Resumed segment=',
        'player\.execution\.visual_resume_confirmed[^\r\n]*Same run resumed after the second Space',
        'player\.execution\.visual_resume_capture[^\r\n]*Captured one Press and one Release',
        'player\.execution\.visual_retry_deferred[^\r\n]*Retry held on the paused run',
        'player\.execution\.visual_retry_sampled\b',
        'player\.execution\.visual_retry_restored[^\r\n]*Retried run presented its first frame while paused',
        'player\.execution\.retry[^\r\n]*Prepared run restarted at zero; runEpoch=',
        'player\.execution\.control[^\r\n]*Resumed segment=',
        'player\.execution\.visual_retry_resumed[^\r\n]*Fresh Space resumed the restored run'
    )
    $previous = -1
    $seen = @{}
    foreach ($marker in $expected) {
        $hits = [regex]::Matches($text, $marker)
        $index = [int]$seen[$marker]
        $count = @($expected | Where-Object { $_ -eq $marker }).Count
        if ($hits.Count -ne $count -or $hits[$index].Index -le $previous) {
            Stop-With-Failure "D-14 expected $count ordered occurrence(s) of $marker"
        }
        $previous = $hits[$index].Index
        $seen[$marker] = $index + 1
    }
    Write-Output "PASS $Case frozen draw, explicit Resume, mapped Press/Release, and Retry deferred until restore"
    exit 0
}

if ($exitCode -ne 0) { Stop-With-Failure "player exited $exitCode, expected 0" }
if ($naturalExpected) {
    $naturalCount = ([regex]::Matches($text, 'player\.lifecycle\.natural_end[^\r\n]*Silent presentation and gameplay settlement confirmed')).Count
    if ($naturalCount -ne 1 -or $completedCount -ne 1 -or $stopCount -ne 0 -or
        $text -notmatch 'player\.run\.completed[^\r\n]*score=\d+ j=\d+/\d+ c=\d+/\d+') {
        Stop-With-Failure "Silent natural end: natural=$naturalCount completed=$completedCount stop=$stopCount"
    }
}
if ($text.Contains('player.failure')) { Stop-With-Failure 'player reported player.failure' }
if ($stopExpected -and $stopCount -ne 1) { Stop-With-Failure "Stop count $stopCount, expected 1" }
if ($stopExpected -and $completedCount -ne 1) { Stop-With-Failure "CompletedRun count $completedCount, expected 1" }
$retryMatches = [regex]::Matches($text, 'player\.execution\.retry.*?runEpoch=(\d+)->(\d+)')
$retryExpected = $isF506SourceSwap -or $Case -in @('retry_stop', 'retry_reload', 'retry_cxc_entry')
if ($retryMatches.Count -ne [int]$retryExpected) {
    Stop-With-Failure "Retry count $($retryMatches.Count), expected $([int]$retryExpected)"
}
if ($retryExpected -and
    [uint64]$retryMatches[0].Groups[2].Value -ne ([uint64]$retryMatches[0].Groups[1].Value + 1)) {
    Stop-With-Failure 'Retry did not advance runEpoch exactly once'
}
if (($isF506SourceSwap -or $Case -eq 'retry_reload') -and
    $text -notmatch '(?s)player\.execution\.retry.*player\.execution\.reload[^\r\n]*state=paused') {
    Stop-With-Failure 'F5 after Retry did not complete paused'
}
if ($isF506SourceSwap) {
    if (-not $f506SwapVerified -or -not $f506GatePublished) {
        Stop-With-Failure 'F506 carrier swap and readiness gate were not verified before load observation'
    }
    if (-not $f506OriginalSemanticIdentity -or -not $f506ReplacementSemanticIdentity) {
        Stop-With-Failure 'F506 fixture compiled semantic identities were not captured'
    }
    $sourcePattern = 'player\.execution\.source[^\r\n]*\bphase=(startup|retry|reload)\b[^\r\n]*\bcontentIdentity=([0-9a-f]{64})\b[^\r\n]*\blogicalReads=(\d+)\b[^\r\n]*\brunEpoch=(\d+)\b[^\r\n]*\bstate=(paused|running|other)\b'
    $sourceMarkers = [regex]::Matches($text, $sourcePattern)
    if ($sourceMarkers.Count -ne 3) {
        Stop-With-Failure "F506 expected exactly 3 loaded-source markers, got $($sourceMarkers.Count)"
    }
    $expectedPhases = @('startup', 'retry', 'reload')
    for ($index = 0; $index -lt $expectedPhases.Count; ++$index) {
        $actualPhase = $sourceMarkers[$index].Groups[1].Value
        if ($actualPhase -cne $expectedPhases[$index]) {
            Stop-With-Failure "F506 source marker $index was '$actualPhase', expected '$($expectedPhases[$index])'"
        }
    }
    $startupIdentity = $sourceMarkers[0].Groups[2].Value
    $retryIdentity = $sourceMarkers[1].Groups[2].Value
    $reloadIdentity = $sourceMarkers[2].Groups[2].Value
    $startupReads = [uint64]$sourceMarkers[0].Groups[3].Value
    $retryReads = [uint64]$sourceMarkers[1].Groups[3].Value
    $reloadReads = [uint64]$sourceMarkers[2].Groups[3].Value
    $startupEpoch = [uint64]$sourceMarkers[0].Groups[4].Value
    $retryEpoch = [uint64]$sourceMarkers[1].Groups[4].Value
    $reloadState = $sourceMarkers[2].Groups[5].Value
    $gateMarkers = [regex]::Matches($text, 'player\.execution\.test_gate[^\r\n]*\bframe=(\d+)\b')
    if ($gateMarkers.Count -ne 1) {
        Stop-With-Failure "F506 expected exactly 1 readiness gate marker, got $($gateMarkers.Count)"
    }
    $gateMarker = $gateMarkers[0]
    if ($gateMarker.Index -le $sourceMarkers[0].Index) {
        Stop-With-Failure 'F506 readiness gate was observed before the startup source marker'
    }
    if ($startupReads -ne 1 -or $retryReads -ne 1 -or $reloadReads -ne 2) {
        Stop-With-Failure "F506 logical read counts were startup=$startupReads retry=$retryReads reload=$reloadReads; expected 1/1/2"
    }
    if ($startupIdentity -cne $f506OriginalSemanticIdentity) {
        Stop-With-Failure "F506 startup content identity $startupIdentity did not match candidate.cxc compiledSemanticIdentity $f506OriginalSemanticIdentity"
    }
    if ($retryIdentity -cne $f506OriginalSemanticIdentity) {
        Stop-With-Failure "F506 Retry content identity $retryIdentity did not retain candidate.cxc compiledSemanticIdentity $f506OriginalSemanticIdentity"
    }
    if ($reloadIdentity -cne $f506ReplacementSemanticIdentity) {
        Stop-With-Failure "F506 Reload content identity $reloadIdentity did not match candidate-b.cxc compiledSemanticIdentity $f506ReplacementSemanticIdentity"
    }
    if ($startupIdentity -cne $f506ExpectedOriginalSemanticIdentity -or
        $retryIdentity -cne $f506ExpectedOriginalSemanticIdentity -or
        $reloadIdentity -cne $f506ExpectedReplacementSemanticIdentity) {
        Stop-With-Failure 'F506 loaded identities did not match the paired expected semantic identity constants'
    }
    if ($reloadIdentity -ceq $startupIdentity) {
        Stop-With-Failure 'F506 Reload did not load the distinct B content identity'
    }
    $zeroIdentity = '0' * 64
    if ($startupIdentity -ceq $zeroIdentity -or $retryIdentity -ceq $zeroIdentity -or
        $reloadIdentity -ceq $zeroIdentity) {
        Stop-With-Failure 'F506 loaded-source marker reported a zero content identity'
    }
    if ($reloadState -cne 'paused') {
        Stop-With-Failure "F506 reload loaded-source state was '$reloadState', expected paused"
    }
    $retryEvent = [regex]::Match($text, 'player\.execution\.retry[^\r\n]*runEpoch=(\d+)->(\d+)')
    if (-not $retryEvent.Success) { Stop-With-Failure 'F506 concrete Retry event was not logged' }
    $reloadEvent = [regex]::Match($text, 'player\.execution\.reload[^\r\n]*state=paused')
    if (-not $reloadEvent.Success) { Stop-With-Failure 'F506 concrete paused Reload event was not logged' }
    if ($gateMarker.Index -ge $retryEvent.Index -or $gateMarker.Index -ge $reloadEvent.Index) {
        Stop-With-Failure 'F506 Retry or Reload was published before the readiness gate was observed'
    }
    $retryFrom = [uint64]$retryEvent.Groups[1].Value
    $retryTo = [uint64]$retryEvent.Groups[2].Value
    if ($startupEpoch -ne $retryFrom -or $retryEpoch -ne $retryTo) {
        Stop-With-Failure "F506 Retry epoch event $retryFrom->$retryTo did not match loaded-source epochs $startupEpoch->$retryEpoch"
    }
    Write-Output "F506 source verified: reads=1/1/2 gateFrame=$($gateMarker.Groups[1].Value) A=$($startupIdentity.Substring(0, 8)) B=$($reloadIdentity.Substring(0, 8)) reloadState=$reloadState"
}
if ($isF506SourceSwap -or $Case -in @('quit_only', 'retry_reload')) {
    if ($stopCount -ne 0) { Stop-With-Failure "Quit-only run sealed $stopCount Stop(s)" }
    if ($completedCount -ne 0) { Stop-With-Failure "Quit-only run delivered $completedCount CompletedRun(s)" }
}
Write-Output "PASS $Case exit=0 retry=$($retryMatches.Count) stop=$stopCount completed=$completedCount"
exit 0
