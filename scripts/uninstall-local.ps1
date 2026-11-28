$ErrorActionPreference = 'Stop'
$expectedRoot = [IO.Path]::GetFullPath((Join-Path $env:LOCALAPPDATA 'Programs\KuroCatLocal'))
$actualRoot = [IO.Path]::GetFullPath($PSScriptRoot)
if ($actualRoot -ne $expectedRoot) { throw 'Uninstaller is not in the expected owned installation directory.' }
$manifestPath = Join-Path $actualRoot 'install-manifest.json'
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if ($manifest.app -ne 'KuroCatLocal') { throw 'Installation ownership check failed.' }
$ownedExe = Join-Path $actualRoot 'KuroCatLocal.exe'
Get-CimInstance Win32_Process -Filter "Name='KuroCatLocal.exe'" | Where-Object { $_.ExecutablePath -eq $ownedExe } | ForEach-Object { Stop-Process -Id $_.ProcessId }
$menuRoot = Join-Path ([Environment]::GetFolderPath('Programs')) 'KuroCat Local'
foreach ($path in @((Join-Path ([Environment]::GetFolderPath('Desktop')) 'KuroCat Local.lnk'),(Join-Path $menuRoot 'KuroCat Local.lnk'))) {
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
}
foreach ($file in @('KuroCatLocal.exe','LICENSE','隐私说明.md','Uninstall.ps1','install-manifest.json')) {
    $path = Join-Path $actualRoot $file
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
}
if ((Test-Path -LiteralPath $menuRoot) -and @(Get-ChildItem -LiteralPath $menuRoot -Force).Count -eq 0) { Remove-Item -LiteralPath $menuRoot }
if (@(Get-ChildItem -LiteralPath $actualRoot -Force).Count -eq 0) { Remove-Item -LiteralPath $actualRoot }
Remove-Item -LiteralPath 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\KuroCatLocal' -ErrorAction SilentlyContinue
Remove-ItemProperty -LiteralPath 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name KuroCatLocal -ErrorAction SilentlyContinue
Write-Output 'KuroCat Local removed. Appearance preferences and manually imported skins were preserved.'
