# Tries a game on a real Windows: the installer, the game itself, and the package for the Microsoft Store with a throwaway signature
param([Parameter(Mandatory)][string]$Game)
$ErrorActionPreference = 'Stop'
$test = (New-Item -ItemType Directory -Force test).FullName
function Play($exe, $name) {
    $dir = (New-Item -ItemType Directory -Force "$test\$name").FullName
    $p = Start-Process $exe -ArgumentList '--test', "`"$dir`"" -PassThru
    if (-not $p.WaitForExit(150000)) { $p.Kill(); Get-Content "$dir\log.txt", "$dir\report.txt"; throw "$name hangs" }
    Get-Content "$dir\log.txt", "$dir\report.txt"
    Add-Type -AssemblyName System.Drawing
    # All of them on one small sheet, which goes into the log as text, for whoever can read the log but not download the files
    $all = @(Get-ChildItem "$dir\*.bmp")
    $sheet = New-Object Drawing.Bitmap 1280, (360 * [Math]::Ceiling($all.Count / 2))
    $g = [Drawing.Graphics]::FromImage($sheet)
    for ($i = 0; $i -lt $all.Count; $i++) { $b = [Drawing.Image]::FromFile($all[$i].FullName); $g.DrawImage($b, 640 * ($i % 2), 360 * [Math]::Floor($i / 2), 640, 360); $b.Dispose() }
    $m = New-Object IO.MemoryStream
    $sheet.Save($m, [Drawing.Imaging.ImageFormat]::Jpeg)
    "SHEET " + (([Convert]::ToBase64String($m.ToArray()) -split '(.{4000})' | Where-Object { $_ }) -join "`nSHEET ")
    Get-ChildItem "$dir\*.bmp" | ForEach-Object { $i = [Drawing.Image]::FromFile($_.FullName); $i.Save($_.FullName -replace 'bmp$', 'png'); $i.Dispose(); Remove-Item $_ }
    if (-not (Select-String -Quiet '^PASSED' "$dir\report.txt")) { throw "$name failed, exit code $($p.ExitCode)" }
}
$setup = (Get-Item "out\$Game-Windows-*-x64-setup.exe").FullName
Start-Process $setup /S -Wait
$home_ = "$env:LOCALAPPDATA\Programs\$Game"
Play "$home_\$Game.exe" 'installed'
Start-Process "$home_\uninstall.exe" /S -Wait
for ($i = 0; (Test-Path "$home_\$Game.exe") -and $i -lt 20; $i++) { Start-Sleep 1 }  # it goes on in a copy of itself
if (Test-Path "$home_\$Game.exe") { throw 'the uninstaller left the game' }

$kit = (Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\bin\10.*\x64\signtool.exe' | Sort-Object FullName)[-1].DirectoryName
$msix = "$test\$Game.msix"
Copy-Item (Get-Item "out\$Game-Windows-*-x64.msix") $msix
& "$kit\makeappx.exe" unpack /o /p $msix /d "$env:TEMP\unpacked"
if ($LASTEXITCODE) { throw 'makeappx does not take the package' }
[xml]$m = Get-Content "$env:TEMP\unpacked\AppxManifest.xml"
$cert = New-SelfSignedCertificate -Type Custom -Subject $m.Package.Identity.Publisher -KeyUsage DigitalSignature -CertStoreLocation Cert:\LocalMachine\My -TextExtension '2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}'
Export-Certificate -Cert $cert -FilePath "$env:TEMP\test.cer" | Out-Null
Import-Certificate "$env:TEMP\test.cer" -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
& "$kit\signtool.exe" sign /sm /fd SHA256 /sha1 $cert.Thumbprint $msix
if ($LASTEXITCODE) { throw 'signtool does not take the package' }
Add-AppxPackage $msix
$installed = Get-AppxPackage $m.Package.Identity.Name
$dir = (New-Item -ItemType Directory -Force "$test\packaged").FullName
Invoke-CommandInDesktopPackage -PackageFamilyName $installed.PackageFamilyName -AppId Game -Command "$($installed.InstallLocation)\$Game.exe" -Args "--test `"$dir`""
for ($i = 0; $i -lt 90 -and -not ((Test-Path "$dir\report.txt") -and (Select-String -Quiet '^(PASSED|FAILED)' "$dir\report.txt")); $i++) { Start-Sleep 1 }
Get-Content "$dir\log.txt", "$dir\report.txt"
if (-not (Select-String -Quiet '^PASSED' "$dir\report.txt")) { throw 'the packaged game failed' }
if (-not (Select-String -Quiet '^package ' "$dir\log.txt")) { throw 'the game does not know that it is a package' }
Remove-Item $msix, "$dir\*.bmp"
Remove-AppxPackage $installed.PackageFullName
