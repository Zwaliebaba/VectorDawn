<#
.SYNOPSIS
  Archives the run reports of one route of the G0 baseline (VD-01). See VD-01-capture.md beside this file.

.DESCRIPTION
  Start this first, then the game. It writes down the machine and the build, and then waits. Each time the
  game writes VectorDawn-last-run.txt, on F9 or when it quits, the report is copied out before the next one
  overwrites it. The first pass is the warm-up. The script changes nothing in the game, its save or the repository.

  PresentMon is used only when its path is given. Nothing is downloaded or installed.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Design\Evidence\G0\CaptureRun.ps1 -Route PrintHallExit
#>
param(
  [Parameter(Mandatory = $true)]
  [ValidateSet('PrintHallExit', 'RelayFight', 'ShorelineSprint')]
  [string]$Route,

  # How many measured samples follow the warm-up.
  [ValidateRange(1, 9)]
  [int]$Samples = 3,

  # Where the archive goes. Outside the repository, or the script refuses.
  [string]$OutputRoot = (Join-Path $env:USERPROFILE 'VectorDawn-G0'),

  # A PresentMon 2.x console program that is already on this PC. Optional.
  [string]$PresentMonPath = '',

  # Anything a reader must know, such as the performance mode of the laptop. No names.
  [string]$Notes = '',

  # The commit whose game sources are measured.
  [string]$BaselineCommit = '83ccd46'
)

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

$ProcessName = 'VectorDawn'
$ReportName = 'VectorDawn-last-run.txt'
$PackagePattern = 'VectorDawn.Development_*' # Identity in VectorDawn/Package.appxmanifest

# A packaged game may write to the real folder or to its package's private copy of it, and so both are read.
function Get-PackageRoots {
  $packages = Join-Path $env:LOCALAPPDATA 'Packages'
  if (Test-Path -LiteralPath $packages) {
    Get-ChildItem -LiteralPath $packages -Directory -Filter $PackagePattern | ForEach-Object { $_.FullName }
  }
}

function Get-ReportFiles {
  $folders = @([IO.Path]::GetTempPath(), (Join-Path $env:LOCALAPPDATA 'Temp'))
  foreach ($root in @(Get-PackageRoots)) {
    $folders += (Join-Path $root 'LocalCache\Local\Temp')
    $folders += (Join-Path $root 'AC\Temp')
    $folders += (Join-Path $root 'TempState')
  }
  foreach ($folder in $folders) {
    $path = Join-Path $folder $ReportName
    if (Test-Path -LiteralPath $path) { Get-Item -LiteralPath $path }
  }
}

function Copy-Saves([string]$Prefix) {
  $places = @(@{ Label = 'real'; Path = (Join-Path $env:LOCALAPPDATA 'VectorDawn\VectorDawn.save') })
  foreach ($root in @(Get-PackageRoots)) {
    $places += @{ Label = 'package'; Path = (Join-Path $root 'LocalCache\Local\VectorDawn\VectorDawn.save') }
  }
  $found = @()
  foreach ($place in $places) {
    if (Test-Path -LiteralPath $place.Path) {
      Copy-Item -LiteralPath $place.Path -Destination (Join-Path $folder "$Prefix-$($place.Label).save")
      $found += $place.Label
    }
  }
  return ,$found
}

function Get-Game { Get-Process -Name $ProcessName -ErrorAction SilentlyContinue | Select-Object -First 1 }

function Write-Json($Value, [string]$Name) {
  $Value | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $folder $Name) -Encoding UTF8
}

# What is wrong with a sample as evidence. An empty list says only that the checks below passed.
function Get-Faults([string]$Text) {
  $faults = @()
  if ($Text -notmatch 'the build: Release for x64') { $faults += 'not a Release x64 build' }
  if ($Text -notmatch 'frames at 1920 by 1080') { $faults += 'not drawn at 1920 by 1080' }
  if ($Text -notmatch 'difficulty as it was left: 2 of') { $faults += 'the difficulty was not left at 2' }
  if ($Text -notmatch 'height 2\.5, to the right 0\.5, behind 4\s') { $faults += 'the camera was not left at its default place' }
  $wantedFalls = 0
  if ($Route -eq 'RelayFight') { $wantedFalls = 1 } # the one before the relay order, on purpose
  if ($Text -notmatch "times the player fell: $wantedFalls\s") { $faults += "the player did not fall $wantedFalls times" }
  if ($Text -match 'client ticks: (\d+)') {
    $leastSeconds = @{ PrintHallExit = 60; RelayFight = 100; ShorelineSprint = 100 }[$Route]
    if ([int]$Matches[1] -lt 30 * $leastSeconds) { $faults += "the session was shorter than $leastSeconds seconds" }
  }
  else { $faults += 'no client ticks in the report' }
  return ,$faults
}

# ---- Before the game starts -------------------------------------------------------------------------

if (Get-Game) { throw 'The game is already running. Quit it, start this script, and then start the game.' }
if ($PresentMonPath -ne '' -and -not (Test-Path -LiteralPath $PresentMonPath -PathType Leaf)) {
  throw 'There is no PresentMon at that path. Leave -PresentMonPath out to measure without it.'
}

$repository = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..')).TrimEnd('\')
$OutputRoot = [IO.Path]::GetFullPath($OutputRoot).TrimEnd('\')
if (($OutputRoot + '\').StartsWith($repository + '\', [StringComparison]::OrdinalIgnoreCase)) {
  throw 'The output must be outside the repository.'
}

# Git's error stream is left alone: Windows PowerShell 5.1 turns a redirected line of it into a fault.
$commit = [string](& git -C $repository rev-parse HEAD)
if ($LASTEXITCODE -ne 0) { throw 'Git could not name the commit.' }
$changes = @(& git -C $repository status --porcelain)
if ($LASTEXITCODE -ne 0) { throw 'Git could not say whether the tree is clean.' }
$sourceChanges = @(& git -C $repository diff --name-only $BaselineCommit -- . ':(exclude)Design/Evidence')
if ($LASTEXITCODE -ne 0) { throw "Git could not compare the tree with $BaselineCommit." }

$folder = Join-Path $OutputRoot (Join-Path $Route ([DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss')))
New-Item -ItemType Directory -Path $folder -Force | Out-Null

Add-Type -AssemblyName System.Windows.Forms
$system = Get-CimInstance Win32_ComputerSystem
$windows = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
$schemes = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes' -ErrorAction SilentlyContinue
$overlay = $null
if ($schemes -and $schemes.PSObject.Properties['ActiveOverlayAcPowerScheme']) { $overlay = $schemes.ActiveOverlayAcPowerScheme }

# Neither the computer's name nor the user's is asked for, and no path is written down.
$environment = [ordered]@{
  route = $Route
  startedUtc = [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ')
  notes = $Notes
  machine = "$($system.Manufacturer) $($system.Model)"
  processor = [string](Get-CimInstance Win32_Processor | Select-Object -First 1).Name
  memoryBytes = $system.TotalPhysicalMemory
  windowsBuild = "$($windows.CurrentBuildNumber).$($windows.UBR)"
  graphics = @(Get-CimInstance Win32_VideoController | ForEach-Object {
      [ordered]@{
        name = $_.Name
        driverVersion = $_.DriverVersion
        widthPixels = $_.CurrentHorizontalResolution
        heightPixels = $_.CurrentVerticalResolution
        refreshHertz = $_.CurrentRefreshRate
      }
    })
  powerLine = [string][System.Windows.Forms.SystemInformation]::PowerStatus.PowerLineStatus
  powerScheme = [string](& powercfg /getactivescheme)
  powerModeOverlay = $overlay
  commit = $commit
  treeIsDirty = ($changes.Count -gt 0)
  baselineCommit = $BaselineCommit
  filesThatDifferFromBaseline = $sourceChanges.Count
  presentMon = ($PresentMonPath -ne '')
  game = $null
}
Write-Json $environment 'environment.json'
if ($environment.powerLine -ne 'Online') { Write-Warning 'The laptop is not on mains power.' }
if ($changes.Count -gt 0) { Write-Warning 'The tree is dirty.' }
if ($sourceChanges.Count -gt 0) { Write-Warning "Files outside Design/Evidence differ from $BaselineCommit." }

# Every report that is there now is an old one, wherever it lies.
$newestSeen = [DateTime]::MinValue
foreach ($file in @(Get-ReportFiles)) {
  if ($file.LastWriteTimeUtc -gt $newestSeen) { $newestSeen = $file.LastWriteTimeUtc }
}

# ---- One pass after another -------------------------------------------------------------------------

Write-Host "Ready for $Route. Start the game now. End every pass with F9."
$badPasses = @()
for ($pass = 0; $pass -le $Samples; ++$pass) {
  $name = "sample-$pass"
  if ($pass -eq 0) { $name = 'warm-up' }
  $savesBefore = Copy-Saves "$name-before"
  $monitor = $null
  if ($PresentMonPath -ne '' -and $pass -gt 0) {
    # Armed here, started by F8 in the game, and finished by itself 60 seconds later.
    $csv = Join-Path $folder "$name-presentmon.csv"
    $monitor = Start-Process -FilePath $PresentMonPath -NoNewWindow -PassThru -ArgumentList @(
      '--process_name', "$ProcessName.exe", '--output_file', "`"$csv`"", '--hotkey', 'F8', '--timed', '60',
      '--terminate_after_timed', '--no_console_stats')
  }
  Write-Host "Waiting for the report of $name."

  $ran = $false
  $report = $null
  $text = ''
  while ($null -eq $report) {
    Start-Sleep -Milliseconds 500
    $game = Get-Game
    if ($game) {
      $ran = $true
      if ($null -eq $environment.game) {
        $environment.game = [ordered]@{ sha256 = $null; writtenUtc = $null }
        try {
          $program = Get-Item -LiteralPath $game.Path
          $environment.game.sha256 = (Get-FileHash -LiteralPath $program.FullName -Algorithm SHA256).Hash
          $environment.game.writtenUtc = $program.LastWriteTimeUtc.ToString('yyyy-MM-ddTHH:mm:ssZ')
        }
        catch { Write-Warning 'The executable could not be read, so its hash is missing.' }
        Write-Json $environment 'environment.json'
      }
    }
    elseif ($ran) { Start-Sleep -Seconds 2 } # it has ended; its report is there by now or never comes

    $newest = Get-ReportFiles | Where-Object { $_.LastWriteTimeUtc -gt $newestSeen } |
      Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
    if ($newest) {
      try { $text = [string](Get-Content -LiteralPath $newest.FullName -Raw) } catch { $text = '' }
      # Only a whole report counts: its first line, and the line about sounds that comes last.
      if ($text -match '^Vector:Dawn, the last run, ended (\d{4}-\d\d-\d\d \d\d:\d\d) UTC' -and $text -match '(?m)^sounds: ') {
        $report = $newest
      }
    }
    if ($null -eq $report -and $ran -and -not $game) {
      if ($monitor -and -not $monitor.HasExited) { Stop-Process -Id $monitor.Id }
      throw "The game ended without a new report for $name. Nothing was archived for it."
    }
  }

  # The report says to the minute when it was written. One that disagrees with its file is not this run's.
  $null = $text -match 'ended (\d{4}-\d\d-\d\d \d\d:\d\d) UTC'
  $ended = [DateTime]::ParseExact($Matches[1], 'yyyy-MM-dd HH:mm', [Globalization.CultureInfo]::InvariantCulture)
  if ([Math]::Abs(($report.LastWriteTimeUtc - $ended).TotalMinutes) -gt 2) {
    if ($monitor -and -not $monitor.HasExited) { Stop-Process -Id $monitor.Id }
    throw "The report found for $name is stale: its text and its file disagree about the time."
  }

  Copy-Item -LiteralPath $report.FullName -Destination (Join-Path $folder "$name-report.txt")
  $newestSeen = $report.LastWriteTimeUtc
  $savesAfter = Copy-Saves "$name-after"
  if ($monitor -and -not $monitor.HasExited) {
    Stop-Process -Id $monitor.Id
    Write-Warning "PresentMon had not finished for $name. Was F8 pressed 60 seconds before F9?"
  }

  $faults = Get-Faults $text
  if ($text.IndexOf($env:USERPROFILE, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
    $faults += 'the report names a folder of the user: remove it before the file goes to Git'
  }
  $location = 'real'
  if ($report.FullName -like '*\Packages\*') { $location = 'package' }
  $presentMonFiles = @(Get-ChildItem -LiteralPath $folder -Filter "$name-presentmon*.csv" | ForEach-Object { $_.Name })
  if ($monitor -and $presentMonFiles.Count -eq 0) { $faults += 'PresentMon wrote nothing: it needs F8, and an administrator' }
  Write-Json ([ordered]@{
      route = $Route
      pass = $pass
      isWarmUp = ($pass -eq 0)
      reportWrittenUtc = $report.LastWriteTimeUtc.ToString('yyyy-MM-ddTHH:mm:ssZ')
      reportLocation = $location
      savesBefore = ($savesBefore -join ', ')
      savesAfter = ($savesAfter -join ', ')
      powerLine = [string][System.Windows.Forms.SystemInformation]::PowerStatus.PowerLineStatus
      presentMonFiles = ($presentMonFiles -join ', ')
      faults = ($faults -join '; ')
    }) "$name.json"
  Write-Host "Archived $name."
  if ($faults.Count -gt 0) {
    Write-Warning ("${name}: " + ($faults -join '; '))
    if ($pass -gt 0) { $badPasses += $pass }
  }
  Start-Sleep -Seconds 3 # a game that is quitting is gone by the time the next pass is waited for
}

# ---- After the last pass ----------------------------------------------------------------------------

[Console]::Beep()
Write-Host 'All passes are archived. Quit the game now: Escape, then Quit.'
while (Get-Game) { Start-Sleep -Milliseconds 500 }
if ($badPasses.Count -gt 0) { Write-Warning "Samples to run again: $($badPasses -join ', ')." }
Write-Host "The archive is in $folder"
