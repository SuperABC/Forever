# (ASCII on purpose: Windows PowerShell 5.1 reads a UTF-8 file without BOM in the local code page.)
# Copy the game's prebuilt editor module from the main project into this mod project:
#   Binaries\Win64\UnrealEditor-Forever.dll      the game's classes, so blueprints with a parent class in the game open and cook here
#   Binaries\Win64\UnrealEditor.modules          module manifest (same engine BuildId as the main project's)
#   Binaries\Win64\ForeverBlueprintVersion.txt   the blueprint interface version, pak.bat puts it into the pak
# This project has no C++ source and is never compiled: it is used only to edit, cook and pack the plugin's assets.
# Assets that need the game's editor tools (ForeverTools) are generated in the main project's editor, see Scripts\TANK.md.
#
# When the main project (or its editor build) is not there, nothing is copied and whatever is already in Binaries\Win64 is used
# as it is - e.g. binaries taken from the mod SDK. Whether anything usable is there is checked by pak.bat, not here.
#
# pak.bat runs this script every time. Run it by hand after rebuilding Forever_UE (build.bat) if you want to open this project
# in the editor with the current classes:
#   powershell -ExecutionPolicy Bypass -File update_forever_binaries.ps1 [-Main <path of Forever_UE>]
param([string]$Main = '')
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
if (-not $Main) { $Main = Join-Path $PSScriptRoot '..\..\..\..\..\Forever_UE' }
$dll = Join-Path $Main 'Binaries\Win64\UnrealEditor-Forever.dll'
$modules = Join-Path $Main 'Binaries\Win64\UnrealEditor.modules'
$headerPath = Join-Path $Main 'Source\Forever\Mod\ForeverBlueprintVersion.h'
if (-not ((Test-Path $dll) -and (Test-Path $modules) -and (Test-Path $headerPath))) {
	Write-Output "update_forever_binaries: no main project build at $Main, keeping the binaries that are already here"
	exit 0
}
$buildId = (Get-Content $modules -Raw | ConvertFrom-Json).BuildId
$header = Get-Content $headerPath -Raw -Encoding UTF8
if ($header -notmatch '(?m)^#define\s+FOREVER_BLUEPRINT_VERSION\s+(\d+)') { throw 'FOREVER_BLUEPRINT_VERSION not found in ForeverBlueprintVersion.h' }
$version = $Matches[1]

$bin = Join-Path $project 'Binaries\Win64'
New-Item -ItemType Directory -Force $bin | Out-Null
# Leftovers of the time this project compiled the game module itself (other modules, pdb, target receipt) would be stale: remove them.
Get-ChildItem $bin -File | Where-Object { $_.Name -notin 'UnrealEditor-Forever.dll', 'UnrealEditor.modules', 'ForeverBlueprintVersion.txt' } | Remove-Item -Force
$copied = $false
$target = Join-Path $bin 'UnrealEditor-Forever.dll'
if (-not (Test-Path $target) -or (Get-Item $dll).LastWriteTimeUtc -ne (Get-Item $target).LastWriteTimeUtc -or (Get-Item $dll).Length -ne (Get-Item $target).Length) {
	Copy-Item -Force $dll $bin
	$copied = $true
}
$manifest = "{`r`n`t`"BuildId`": `"$buildId`",`r`n`t`"Modules`": `r`n`t{`r`n`t`t`"Forever`": `"UnrealEditor-Forever.dll`"`r`n`t}`r`n}"
[System.IO.File]::WriteAllText((Join-Path $bin 'UnrealEditor.modules'), $manifest, (New-Object System.Text.UTF8Encoding($false)))
[System.IO.File]::WriteAllText((Join-Path $bin 'ForeverBlueprintVersion.txt'), "$version`r`n", (New-Object System.Text.ASCIIEncoding))
Write-Output "update_forever_binaries: $(if ($copied) { 'copied' } else { 'up to date' }), blueprint interface version $version, engine build $buildId"

# Game assets that this mod's assets reference by their /Game path and that must be the game's own files (same asset identity),
# kept in this project's Content\ (not in the plugin, so they are not packed): the game provides them at run time.
#   Asset\Vegetation\Material\MPC_Wind.uasset   wind parameters read by the plugin's tree material (M_Tree), see Forever_Mod\README.md
foreach ($shared in @('Asset\Vegetation\Material\MPC_Wind.uasset')) {
	$from = Join-Path $Main (Join-Path 'Content' $shared)
	$to = Join-Path $project (Join-Path 'Content' $shared)
	if (Test-Path $from) {
		New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
		if (-not (Test-Path $to) -or (Get-FileHash $from).Hash -ne (Get-FileHash $to).Hash) {
			Copy-Item -Force $from $to
			Write-Output "update_forever_binaries: copied shared game asset $shared"
		}
	}
}

# The config sections that cooked content depends on must match the game's (materials and shaders are cooked with them).
# Only warn: this project's Config\DefaultEngine.ini is a tracked file and is edited by hand.
function Read-IniSections($path) {
	$result = @{}
	$current = $null
	foreach ($line in (Get-Content $path -Encoding UTF8)) {
		$text = $line.Trim()
		if ($text -match '^\[(.+)\]$') { $current = $Matches[1]; if (-not $result.ContainsKey($current)) { $result[$current] = New-Object System.Collections.Generic.List[string] }; continue }
		if ($null -eq $current -or $text -eq '' -or $text.StartsWith(';')) { continue }
		$result[$current].Add($text)
	}
	return $result
}
$mainIni = Read-IniSections (Join-Path $Main 'Config\DefaultEngine.ini')
$ownIni = Read-IniSections (Join-Path $project 'Config\DefaultEngine.ini')
foreach ($section in '/Script/Engine.RendererSettings', '/Script/WindowsTargetPlatform.WindowsTargetSettings',
	'/Script/HardwareTargeting.HardwareTargetingSettings', '/Script/Engine.CollisionProfile', '/Script/Engine.PhysicsSettings') {
	$a = if ($mainIni.ContainsKey($section)) { $mainIni[$section] -join "`n" } else { '' }
	$b = if ($ownIni.ContainsKey($section)) { $ownIni[$section] -join "`n" } else { '' }
	if ($a -ne $b) {
		Write-Output "update_forever_binaries: WARNING: [$section] in Config\DefaultEngine.ini differs from the main project's; copy that section over"
	}
}
