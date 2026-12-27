# Puts the screenshots into the log as text, for whoever can read the log but not download files.
Add-Type -A System.Drawing
Get-ChildItem (Join-Path $PSScriptRoot "..\target\shots\*.png") | ForEach-Object {
  $from = [Drawing.Image]::FromFile($_.FullName)
  $to = New-Object Drawing.Bitmap 960, 540
  $g = [Drawing.Graphics]::FromImage($to); $g.InterpolationMode = "HighQualityBicubic"; $g.DrawImage($from, 0, 0, 960, 540)
  $m = New-Object IO.MemoryStream; $to.Save($m, [Drawing.Imaging.ImageFormat]::Jpeg)
  $text = [Convert]::ToBase64String($m.ToArray())
  for ($i = 0; $i -lt $text.Length; $i += 4000) { "SHOT $($_.BaseName) " + $text.Substring($i, [Math]::Min(4000, $text.Length - $i)) }
}
