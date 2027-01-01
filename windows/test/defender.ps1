$ErrorActionPreference = "Stop"
$state = Get-MpComputerStatus
$state | Format-List AMServiceEnabled,AntivirusEnabled,AntivirusSignatureVersion,AntivirusSignatureAge
if (!$state.AMServiceEnabled -or !$state.AntivirusEnabled -or $state.AntivirusSignatureAge -gt 1) { throw "Current Microsoft Defender required" }
$start = Get-Date
$root = (Resolve-Path target/packages).Path
$dir = Join-Path $env:RUNNER_TEMP "cove-scan"
New-Item -Type Directory $dir | Out-Null
$scan = "$env:ProgramFiles\Windows Defender\MpCmdRun.exe"
function Test-CoveFile($file) {
    $hash = (Get-FileHash -LiteralPath $file).Hash
    Write-Host "$file SHA256 $hash"
    & $scan -Scan -ScanType 3 -File "$file"
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $file) -or (Get-FileHash -LiteralPath $file).Hash -ne $hash) { throw "Defender scan failed or file changed: $file" }
}
try {
    foreach ($app in "Cove","CovePlayer") {
        foreach ($format in "setup.exe","msix") {
            $files = @(Get-ChildItem "$root\$app-Windows-*-$format")
            if ($format -eq "msix") { $files = @(Get-ChildItem "$root\$app-Windows-*.msix") }
            if ($files.Count -ne 1) { throw "Expected one $app $format" }
            $pkg = $files[0].FullName
            Test-CoveFile $pkg
            $out = "$dir\$app-$format"
            & 7z x "$pkg" "-o$out" -y
            if ($LASTEXITCODE -ne 0) { throw "Extraction failed" }
            Test-CoveFile "$out\$app.exe"
            Test-CoveFile "$out\WebView2Loader.dll"
        }
    }
} finally {
    $hits = @(Get-MpThreatDetection | Where-Object { $_.InitialDetectionTime -ge $start -and ($_.Resources -match 'cove-scan|target[\\/]packages') })
    if ($hits.Count) { $hits | Format-List ThreatID,Resources,ActionSuccess; throw "Defender reported a detection" }
}
