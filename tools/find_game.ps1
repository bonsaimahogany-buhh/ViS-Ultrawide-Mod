# Prints the game's folder, as recorded by Steam. Used by install.ps1 and test_run.ps1.
$ErrorActionPreference = "Stop"
$id = 3934250
$found = (Get-ItemProperty "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App $id" -ErrorAction SilentlyContinue).InstallLocation
if (-not $found -or -not (Test-Path "$found\village.exe")) { throw "Village in the Shade not found. Run install.ps1 -Game `"<the folder with village.exe>`" instead." }
$found
