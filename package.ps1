# Builds the mod and packs everything a player needs into release\ViSWidescreen-<version>.zip.
# The files sit at the top of the zip, so it can be extracted straight into the game folder.
# Also packs the matching source, which the GPL requires to be offered along with the built mod.
$ErrorActionPreference = "Stop"
# The version is the one the mod writes to its log. The README has to carry the same one.
if ((Get-Content "$PSScriptRoot\src\dllmain.cpp" -Raw) -notmatch 'ViS Widescreen Mod (\d+\.\d+\.\d+)') { throw "Version not found in dllmain.cpp" }
$version = $Matches[1]
if ((Get-Content "$PSScriptRoot\dist\ViSWidescreen_README.txt" -TotalCount 1) -ne "ViS Widescreen Mod $version") { throw "The README's first line isn't version $version" }
$asi = "$PSScriptRoot\build\ViSWidescreen.asi"
if (Test-Path $asi) { Remove-Item $asi } # so a failed build can't pack an old file
& cmd /c "`"$PSScriptRoot\build.bat`"" | Select-Object -Last 1
if (-not (Test-Path $asi)) { throw "Build failed" }
$stage = "$PSScriptRoot\build\package"
if (Test-Path $stage) { Remove-Item $stage -Recurse }
New-Item -ItemType Directory $stage, "$PSScriptRoot\release" -Force | Out-Null
Copy-Item "$PSScriptRoot\downloads\asiloader\Ultimate-ASI-Loader-NoPDB_x64\dinput8.dll" "$stage\winmm.dll" # see install.ps1
Copy-Item $asi, "$PSScriptRoot\dist\*" $stage
Copy-Item "$PSScriptRoot\LICENSE" "$stage\ViSWidescreen_LICENSE.txt"
$zip = "$PSScriptRoot\release\ViSWidescreen-$version.zip"
Compress-Archive -Path "$stage\*" -DestinationPath $zip -Force
"packed $zip"

# Source: every file Git tracks, as it is now, plus the SafetyHook and Zydis code that is built in.
$name = "ViSWidescreen-$version-source"
$src = "$PSScriptRoot\build\$name"
if (Test-Path $src) { Remove-Item $src -Recurse }
$list = @(git -C $PSScriptRoot ls-files)
if (-not $list) { throw "Git listed no files" }
$list += Get-ChildItem "$PSScriptRoot\downloads\safetyhook\safetyhook-amalgamated-zydis\amalgamated-dist" -File | ForEach-Object { $_.FullName.Substring($PSScriptRoot.Length + 1) }
foreach ($f in $list) {
  $to = Join-Path $src $f
  New-Item -ItemType Directory (Split-Path $to) -Force | Out-Null
  Copy-Item -LiteralPath (Join-Path $PSScriptRoot $f) $to
}
# Not Compress-Archive: Windows PowerShell's writes folder names with "\", which unpacks badly on Linux.
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$out = "$PSScriptRoot\release\$name.zip"
if (Test-Path $out) { Remove-Item $out }
$z = [IO.Compression.ZipFile]::Open($out, "Create")
foreach ($f in $list) { [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, (Join-Path $src $f), "$name/" + $f.Replace("\", "/")) }
$z.Dispose()
"packed $PSScriptRoot\release\$name.zip"
