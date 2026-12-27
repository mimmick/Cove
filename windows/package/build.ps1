# Builds the installers and the Microsoft Store packages of both apps into target\release\packages.
# The Store gives each app its own name and publisher. Pass them once they are known:
#   build.ps1 -Prefix "12345Name." -Publisher "CN=..." -PublisherName "..."
param([string]$Prefix = "Cove.", [string]$Publisher = "CN=Cove", [string]$PublisherName = "Cove")
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
Set-Location (Join-Path $PSScriptRoot "..")
$version = [regex]::Match((Get-Content Cargo.toml -Raw), 'version = "(\d+\.\d+\.\d+)"').Groups[1].Value
$out = "target\release\packages"
New-Item -ItemType Directory -Force $out | Out-Null

cargo build --release --locked
$iscc = (Get-Command iscc -ErrorAction SilentlyContinue).Source
if (!$iscc) { $iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" }
foreach ($app in "Cove", "CovePlayer") { & $iscc /Q "/DApp=$app" "/DVersion=$version" package\setup.iss }

cargo build --release --locked --features store --target-dir target\store
$makeappx = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\makeappx.exe" | Sort-Object FullName | Select-Object -Last 1
$details = @{
  Cove = @{ Name = "CoveTV"; Title = "Cove"; Description = "A home screen for your apps, games, shows and photos."
    Extensions = '<desktop:Extension Category="windows.startupTask" Executable="Cove.exe" EntryPoint="Windows.FullTrustApplication"><desktop:StartupTask TaskId="CoveStartup" Enabled="false" DisplayName="Cove"/></desktop:Extension>' }
  CovePlayer = @{ Name = "CovePlayer"; Title = "Cove Player"; Description = "A web browser with a built-in ad blocker, made for controllers and big screens."; Extensions = "" }
}
foreach ($app in $details.Keys) {
  $d = $details[$app]
  $dir = "target\store\$app"
  if (Test-Path $dir) { Remove-Item -Recurse $dir }
  New-Item -ItemType Directory $dir | Out-Null
  Copy-Item "target\store\release\$app.exe" $dir
  Copy-Item -Recurse "package\images\$app" "$dir\Images"
  $text = Get-Content package\AppxManifest.xml -Raw
  $values = @{ NAME = $Prefix + $d.Name; PUBLISHER = $Publisher; PUBLISHERNAME = $PublisherName; VERSION = $version; TITLE = $d.Title; APP = $app; DESCRIPTION = $d.Description }
  foreach ($k in $values.Keys) { $text = $text.Replace("@$k@", [Security.SecurityElement]::Escape($values[$k])) }
  $text = $text.Replace("@EXTENSIONS@", $d.Extensions).Replace("<Extensions></Extensions>", "")
  Set-Content "$dir\AppxManifest.xml" $text -Encoding utf8
  # An index of the pictures lets Windows pick the size it needs.
  Push-Location $dir
  $makepri = Join-Path $makeappx.DirectoryName "makepri.exe"
  & $makepri createconfig /cf priconfig.xml /dq en-us /o | Out-Null
  & $makepri new /pr . /cf priconfig.xml /of resources.pri /o | Out-Null
  Remove-Item priconfig.xml
  Pop-Location
  & $makeappx.FullName pack /o /d $dir /p "$out\$app-Windows-$version-x64.msix" | Out-Null
}
Get-ChildItem $out | ForEach-Object { "{0}  {1}  {2:N1} MB" -f (Get-FileHash $_.FullName).Hash.ToLower(), $_.Name, ($_.Length / 1MB) }
