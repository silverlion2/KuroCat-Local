$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$artifact = Join-Path $repoRoot 'dist\KuroCatLocal.exe'
if (-not (Test-Path -LiteralPath $artifact)) { throw 'Build dist\KuroCatLocal.exe first.' }
& python (Join-Path $PSScriptRoot 'verify-local-privacy.py') --imports (Join-Path $repoRoot 'build\imports.txt')
if ($LASTEXITCODE -ne 0) { throw 'Privacy checks failed.' }
$installRoot = [IO.Path]::GetFullPath((Join-Path $env:LOCALAPPDATA 'Programs\KuroCatLocal'))
$ownedExe = Join-Path $installRoot 'KuroCatLocal.exe'
if ((Test-Path -LiteralPath $installRoot) -and @(Get-ChildItem -LiteralPath $installRoot -Force).Count -gt 0 -and
    -not (Test-Path -LiteralPath (Join-Path $installRoot 'install-manifest.json'))) { throw 'Existing directory is not owned by this installer.' }
if (Test-Path -LiteralPath $ownedExe) {
    if (-not (Test-Path -LiteralPath (Join-Path $installRoot 'install-manifest.json'))) { throw 'Existing directory is not owned by this installer.' }
    Get-CimInstance Win32_Process -Filter "Name='KuroCatLocal.exe'" | Where-Object { $_.ExecutablePath -eq $ownedExe } | ForEach-Object { Stop-Process -Id $_.ProcessId }
}
New-Item -ItemType Directory -Path $installRoot -Force | Out-Null
Copy-Item -LiteralPath $artifact -Destination $ownedExe
Copy-Item -LiteralPath (Join-Path $repoRoot 'LICENSE') -Destination (Join-Path $installRoot 'LICENSE')
Copy-Item -LiteralPath (Join-Path $repoRoot 'docs\LOCAL_PRIVACY.md') -Destination (Join-Path $installRoot '隐私说明.md')
$uninstallSource = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'uninstall-local.ps1') -Raw -Encoding utf8
[IO.File]::WriteAllText((Join-Path $installRoot 'Uninstall.ps1'), $uninstallSource, [Text.UTF8Encoding]::new($true))
$sourceHash = (Get-FileHash -LiteralPath $artifact -Algorithm SHA256).Hash
$installedHash = (Get-FileHash -LiteralPath $ownedExe -Algorithm SHA256).Hash
if ($sourceHash -ne $installedHash) { throw 'Installed binary hash mismatch.' }
$sourceCommit = (& git -C $repoRoot rev-parse HEAD).Trim()
$manifest = [ordered]@{ app='KuroCatLocal'; version='1.5.5'; sourceCommit=$sourceCommit; sha256=$installedHash; installedAt=(Get-Date).ToUniversalTime().ToString('o'); files=@('KuroCatLocal.exe','LICENSE','隐私说明.md','Uninstall.ps1','install-manifest.json') }
$manifest | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $installRoot 'install-manifest.json') -Encoding utf8
$shell = New-Object -ComObject WScript.Shell
$shortcutPaths = @((Join-Path ([Environment]::GetFolderPath('Desktop')) 'KuroCat Local.lnk'))
$menuRoot = Join-Path ([Environment]::GetFolderPath('Programs')) 'KuroCat Local'
New-Item -ItemType Directory -Path $menuRoot -Force | Out-Null
$shortcutPaths += Join-Path $menuRoot 'KuroCat Local.lnk'
foreach ($shortcutPath in $shortcutPaths) {
    $shortcut = $shell.CreateShortcut($shortcutPath)
    $shortcut.TargetPath = $ownedExe
    $shortcut.WorkingDirectory = $installRoot
    $shortcut.Description = '离线桌宠：匿名打字音符、鼠标互动、本次时长统计'
    $shortcut.Save()
}
$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\KuroCatLocal'
New-Item -Path $uninstallKey -Force | Out-Null
$uninstallCommand = 'powershell.exe -NoProfile -File "' + (Join-Path $installRoot 'Uninstall.ps1') + '"'
foreach ($entry in @{ DisplayName='KuroCat Local（离线隐私版）'; DisplayVersion='1.5.5'; Publisher='KuroCat Local fork (MIT; upstream chanke17)'; InstallLocation=$installRoot; DisplayIcon=$ownedExe; UninstallString=$uninstallCommand }.GetEnumerator()) {
    New-ItemProperty -Path $uninstallKey -Name $entry.Key -Value $entry.Value -PropertyType String -Force | Out-Null
}
New-ItemProperty -Path $uninstallKey -Name NoModify -Value 1 -PropertyType DWord -Force | Out-Null
New-ItemProperty -Path $uninstallKey -Name NoRepair -Value 1 -PropertyType DWord -Force | Out-Null
Write-Output ([pscustomobject]@{ InstallPath=$ownedExe; SHA256=$installedHash; SourceCommit=$sourceCommit; StartupEnabled=$false } | ConvertTo-Json)
