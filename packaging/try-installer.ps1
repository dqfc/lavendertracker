# Installs, updates, moves and removes the program with its installer, and looks
# whether everything is where it should be. GitHub runs this for every build.
# It changes the account that runs it, so do not use it on your own computer.
param([Parameter(Mandatory)][string]$Setup)
$ErrorActionPreference = 'Stop'

$standard = "$env:LOCALAPPDATA\Programs\Lavender Tracker"
$entry = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\LavenderTracker'
$startMenu = "$([Environment]::GetFolderPath('Programs'))\Lavender Tracker.lnk"
$desktop = "$([Environment]::GetFolderPath('Desktop'))\Lavender Tracker.lnk"

function Check([string]$What, $Is) {
    if (-not $Is) { throw "This is not so: $What" }
    "ok: $What"
}
# For what happens a moment later: looks again and again, for up to 20 seconds.
function Check-Soon([string]$What, [scriptblock]$Is) {
    for ($try = 0; $try -lt 100 -and -not (& $Is); $try++) { Start-Sleep -Milliseconds 200 }
    Check $What (& $Is)
}
function Run([string]$File, [string]$Arguments) {
    (Start-Process $File $Arguments -Wait -PassThru).ExitCode
}

'--- Install'
Check 'it installs' ((Run $Setup '/S') -eq 0)
Check 'the program is there' (Test-Path "$standard\lavendertracker.exe")
Check 'it is in the Start menu' (Test-Path $startMenu)
Check 'it is on the desktop' (Test-Path $desktop)
Check 'it is in the list of programs' ((Get-ItemProperty $entry).DisplayName -eq 'Lavender Tracker')

'--- Open a song with a double-click'
$song = "$env:TEMP\a small song.lavender"
Copy-Item "$PSScriptRoot\..\tests\scale.lavender" $song
Start-Process $song
for ($i = 0; $i -lt 30 -and -not $app.MainWindowTitle; $i++) {
    Start-Sleep 1
    $app = Get-Process lavendertracker -ErrorAction Ignore | Select-Object -First 1
}
Check "its window opened the song: $($app.MainWindowTitle)" ($app.MainWindowTitle -like '*scale*' -or $app.MainWindowTitle -like '*a small song*')
Check 'the installed one runs' ($app.Path -eq "$standard\lavendertracker.exe")

'--- Update'
Check 'it refuses while the program is open' ((Run $Setup '/S') -ne 0)
Check 'the open program is still complete' (Test-Path "$standard\Qt6Core.dll")
Stop-Process $app
$app.WaitForExit()
Copy-Item $song "$standard\my song.lavender"
Remove-Item $desktop
Check 'it updates' ((Run $Setup '/S') -eq 0)
Check 'the program is there' (Test-Path "$standard\lavendertracker.exe")
Check 'a song in its folder is still there' (Test-Path "$standard\my song.lavender")
Check 'a deleted desktop icon stays away' (-not (Test-Path $desktop))

'--- Move to another folder'
$other = "$env:TEMP\Music tools\Lavender"
Check 'it installs there' ((Run $Setup "/S /D=$other") -eq 0)
Check 'the program is there' (Test-Path "$other\lavendertracker.exe")
Check 'only the song is left in the old folder' ((Get-ChildItem $standard -Name) -eq 'my song.lavender')

'--- Remove'
# The uninstaller lets a copy of itself do the work, and does not wait for it.
Check 'it uninstalls' ((Run "$other\uninstall.exe" '/S') -eq 0)
Check-Soon 'the folder is gone' { -not (Test-Path $other) }
Check-Soon 'the Start menu entry is gone' { -not (Test-Path $startMenu) }
Check-Soon 'it is not in the list of programs' { -not (Test-Path $entry) }
Check-Soon 'the file type is gone' { -not (Test-Path 'HKCU:\Software\Classes\LavenderTracker.Song') -and -not (Test-Path 'HKCU:\Software\Classes\.lavender') }
Check 'the song is still there' (Test-Path "$standard\my song.lavender")
Remove-Item -Recurse $standard
