@echo off
rem Count lines in .h/.cpp files under Forever_UE\Source\{Dependence,Core,Basic,Forever}.
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$root = (Get-Location).Path + '\';" ^
  "$dirs = 'Dependence','Core','Basic','Forever','Test' | ForEach-Object { 'Forever_UE\Source\' + $_ };" ^
  "$files = Get-ChildItem -Path $dirs -Recurse -File -Include *.h,*.cpp;" ^
  "$rows = $files | ForEach-Object { $l = [IO.File]::ReadAllLines($_.FullName); $rel = $_.FullName.Substring($root.Length); $p = $rel.Split('\'); $g = if ($p.Length -ge 3) { $p[0..2] -join '\' } else { $p[0] }; [pscustomobject]@{ Group = $g; Lines = $l.Count; NonBlank = @($l | Where-Object { $_.Trim() -ne '' }).Count } };" ^
  "$rows | Group-Object Group | ForEach-Object { [pscustomobject]@{ Folder = $_.Name; Files = $_.Count; Lines = ($_.Group | Measure-Object Lines -Sum).Sum; NonBlank = ($_.Group | Measure-Object NonBlank -Sum).Sum } } | Sort-Object Lines -Descending | Format-Table -AutoSize;" ^
  "Write-Host ('Total: {0} files, {1} lines, {2} non-blank lines' -f $rows.Count, ($rows | Measure-Object Lines -Sum).Sum, ($rows | Measure-Object NonBlank -Sum).Sum)"
echo.
pause
