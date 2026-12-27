# Closes the game politely, installs the current build, starts the game through Steam, prints the mod's log.
$game = & "$PSScriptRoot\find_game.ps1"
$p = Get-Process village -ErrorAction SilentlyContinue
if ($p) { [void]$p.CloseMainWindow(); if (-not $p.WaitForExit(10000)) { throw "Game did not close." } ; Start-Sleep 1 }
& "$PSScriptRoot\..\install.ps1"
Start-Process "steam://rungameid/3934250"
for ($i = 0; $i -lt 30 -and -not (Get-Process village -ErrorAction SilentlyContinue); $i++) { Start-Sleep 1 }
Start-Sleep 8
Get-Content "$game\ViSWidescreen.log"
if (-not (Get-Process village -ErrorAction SilentlyContinue)) { "GAME IS NOT RUNNING" }
