# (ASCII on purpose, see export_sdk.ps1.)
# Create a new mod UE project from the SDK template:
#   powershell -ExecutionPolicy Bypass -File new_mod_project.ps1 -Name MyMod -Destination D:\Mods
# Result: D:\Mods\MyMod\ with MyMod.uproject, the prebuilt game module in Binaries\Win64, an empty content plugin
# Plugins\MyMod (its assets are /MyMod/... in the game) and pak.bat. See README.md.
param(
	[Parameter(Mandatory = $true)][string]$Name,
	[Parameter(Mandatory = $true)][string]$Destination
)
$ErrorActionPreference = 'Stop'
if ($Name -notmatch '^[A-Za-z][A-Za-z0-9_]*$') { throw 'Name must start with a letter and contain only letters, digits and underscores.' }
$template = Join-Path $PSScriptRoot 'Template'
if (-not (Test-Path (Join-Path $template 'Binaries\Win64\UnrealEditor-Forever.dll'))) {
	throw "No prebuilt game module in $template. Use the exported SDK (export_sdk.ps1 output), not the template sources in the repository."
}
$project = Join-Path $Destination $Name
if (Test-Path $project) { throw "$project already exists." }
New-Item -ItemType Directory -Force $project | Out-Null
Copy-Item -Recurse -Force (Join-Path $template '*') $project
Rename-Item (Join-Path $project 'Project.uproject') "$Name.uproject"

$plugin = Join-Path $project "Plugins\$Name"
New-Item -ItemType Directory -Force (Join-Path $plugin 'Content') | Out-Null
$descriptor = [ordered]@{
	FileVersion = 3
	Version = 1
	VersionName = '1.0'
	FriendlyName = $Name
	Description = ''
	Category = 'Other'
	CanContainContent = $true
	Installed = $false
}
[System.IO.File]::WriteAllText((Join-Path $plugin "$Name.uplugin"), ($descriptor | ConvertTo-Json), (New-Object System.Text.UTF8Encoding($false)))
Write-Output "new_mod_project: $project  (content goes into Plugins\$Name\Content, then run pak.bat)"
