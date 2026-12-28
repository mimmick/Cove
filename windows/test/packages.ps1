# Installs the finished installers and Store packages on this machine, starts them, and removes them again. For test machines only.
$ErrorActionPreference = "Stop"
$out = Resolve-Path (Join-Path $PSScriptRoot "..\target\packages")
$shots = Join-Path $PSScriptRoot "..\target\shots"
New-Item -ItemType Directory -Force $shots | Out-Null
Add-Type -A System.Windows.Forms, System.Drawing
function Shot($name) {
  $s = [Windows.Forms.Screen]::PrimaryScreen.Bounds; $b = New-Object Drawing.Bitmap $s.Width, $s.Height
  [Drawing.Graphics]::FromImage($b).CopyFromScreen(0, 0, 0, 0, $b.Size); $b.Save((Join-Path $shots "$name.png"))
}
# Waits for the program itself, and not for an app that it leaves open.
function Finish($file, $arguments) { $p = Start-Process $file $arguments -PassThru; $null = $p.Handle; if (!$p.WaitForExit(120000)) { Shot "stuck"; throw "FAILED $file did not finish" }; $p.ExitCode }
function Must($ok, $what) { if ($ok) { "ok     $what" } else { throw "FAILED $what" } }
foreach ($app in "Cove", "CovePlayer") {
  $setup = Get-Item "$out\$app-Windows-*-setup.exe"
  Must ((Finish $setup "/S") -eq 0) "$app installs"
  $path = (Get-ItemProperty "HKCU:\Software\Cove\$app").Path
  Must (Test-Path $path) "$app is at $path"
  Start-Process $path; Start-Sleep 8
  Must (Get-Process $app -ErrorAction SilentlyContinue) "$app runs"
  Shot "installed-$app"
  # Installing over the running app closes it and opens it again.
  $old = (Get-Process $app).Id
  $env:COVE_TEST_INSTALLER = $setup.FullName
  & "$PSScriptRoot\..\target\update-test.exe" --exact win::update::local_installer --ignored
  Must ($LASTEXITCODE -eq 0) "$app accepts a verified installer and rejects a damaged copy"
  Remove-Item Env:COVE_TEST_INSTALLER
  for ($i=0; $i -lt 60; $i++) {
    Start-Sleep -Milliseconds 500
    if (Get-Process $app -ErrorAction SilentlyContinue | Where-Object Id -ne $old) { break }
  }
  Start-Sleep 3
  $new = Get-Process $app -ErrorAction SilentlyContinue
  Must ($new -and $new.Id -ne $old) "$app updates itself while it runs"
  # The uninstaller asks the app to close.
  $null = Finish (Join-Path (Split-Path $path) "uninstall.exe") "/S"; Start-Sleep 5
  Must (!(Test-Path $path) -and !(Test-Path "HKCU:\Software\Cove\$app")) "$app uninstalls"
}
# The Store signs packages itself. Here a throwaway certificate stands in for it.
$cert = New-SelfSignedCertificate -Type Custom -Subject "CN=Cove" -KeyUsage DigitalSignature -CertStoreLocation Cert:\CurrentUser\My -TextExtension "2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}"
$cer = Join-Path $env:TEMP "cove-test.cer"; Export-Certificate -Cert $cert -FilePath $cer | Out-Null
Import-Certificate $cer -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
$sign = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\signtool.exe" | Sort-Object FullName | Select-Object -Last 1
foreach ($app in "Cove", "CovePlayer") {
  $copy = Join-Path $env:TEMP "$app.msix"; Copy-Item (Get-Item "$out\$app-Windows-*.msix") $copy -Force
  & $sign.FullName sign /fd SHA256 /sha1 $cert.Thumbprint $copy | Out-Null
  Must ($LASTEXITCODE -eq 0) "$app package can be signed"
  Add-AppxPackage $copy
}
foreach ($app in "Cove", "CovePlayer") {
  $name = if ($app -eq "Cove") { "Cove.CoveTV" } else { "Cove.CovePlayer" }
  $p = Get-AppxPackage $name; Must $p "$app package installs as $($p.PackageFamilyName)"
  Start-Process "shell:AppsFolder\$($p.PackageFamilyName)!$app"; Start-Sleep 9
  Must (Get-Process $app -ErrorAction SilentlyContinue | Where-Object Path -like "*WindowsApps*") "$app runs from its package"
  Shot "store-$app"
  Stop-Process -Name $app -Force
}
Get-AppxPackage "Cove.*" | Remove-AppxPackage

if ($env:GITHUB_ACTIONS -eq 'true' -and $env:COVE_VERIFY_GAMES -eq '1') {
  & "$PSScriptRoot\..\target\update-test.exe" --exact win::update::live_games --ignored --nocapture
  Must ($LASTEXITCODE -eq 0) 'Cove upgrades both games from live GitHub assets'
}
