# Copies the mod next to village.exe. Run with -Uninstall to remove it again.
# winmm.dll is Ultimate ASI Loader: the game loads it by that name, and it then loads the .asi.
# It is not installed as dinput8.dll because Canopy, the loader most other mods need, uses that name.
# The game is found through Steam; pass -Game with the folder of village.exe to override that.
param([string]$Game, [switch]$Uninstall)
$ErrorActionPreference = "Stop"
if (-not $Game) { $Game = & "$PSScriptRoot\tools\find_game.ps1" }
$loader = "$PSScriptRoot\downloads\asiloader\Ultimate-ASI-Loader-NoPDB_x64\dinput8.dll"
$files = [ordered]@{
  "winmm.dll"         = $loader
  "ViSUltrawide.asi" = "$PSScriptRoot\build\ViSUltrawide.asi"
  "ViSUltrawide.ini" = "$PSScriptRoot\dist\ViSUltrawide.ini"
}
if (-not (Test-Path "$Game\village.exe")) { throw "village.exe not found in $Game" }
if (Get-Process village -ErrorAction SilentlyContinue) { throw "Close the game first." }
function Test-OurLoader($path) { (Test-Path $path) -and (Get-FileHash $path).Hash -eq (Get-FileHash $loader).Hash }
# Never touch a winmm.dll that belongs to another mod.
if ((Test-Path "$Game\winmm.dll") -and -not (Test-OurLoader "$Game\winmm.dll")) { throw "A different winmm.dll is already in the game folder." }
# Versions up to 0.3.1 installed the loader as dinput8.dll. Remove that copy, but never Canopy's.
if (Test-OurLoader "$Game\dinput8.dll") { Remove-Item "$Game\dinput8.dll"; "removed our old dinput8.dll" }
# Up to 0.3.4 the mod was called ViSWidescreen. Keep the player's settings and remove the rest.
$old = "$Game\ViSWidescreen"
if (-not $Uninstall -and (Test-Path "$old.ini") -and -not (Test-Path "$Game\ViSUltrawide.ini")) {
  (Get-Content "$old.ini") -replace '^\[Widescreen\]', '[Ultrawide]' | Set-Content "$Game\ViSUltrawide.ini" -Encoding Ascii
  "carried over your settings"
}
foreach ($f in ".asi", ".ini", ".log", "_README.txt", "_LICENSE.txt", "_THIRDPARTY.txt") { if (Test-Path "$old$f") { Remove-Item "$old$f"; "removed ViSWidescreen$f" } }
if ($Uninstall) {
  foreach ($f in @($files.Keys) + "ViSUltrawide.log", "ViSUltrawide_README.txt", "ViSUltrawide_LICENSE.txt", "ViSUltrawide_THIRDPARTY.txt") { if (Test-Path "$Game\$f") { Remove-Item "$Game\$f"; "removed $f" } }
} else {
  foreach ($f in $files.Keys) {
    # An existing .ini may hold the player's own settings.
    if ($f -like "*.ini" -and (Test-Path "$Game\$f")) { "kept your existing $f"; continue }
    Copy-Item $files[$f] "$Game\$f"; "installed $f"
  }
}
