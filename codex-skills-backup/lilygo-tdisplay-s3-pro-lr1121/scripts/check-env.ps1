Write-Host "Checking LilyGO T-Display S3 Pro LR1121 development environment..."

$commands = @(
  @{ Name = "VS Code"; Command = "code"; Args = "--version" },
  @{ Name = "Python"; Command = "python"; Args = "--version" },
  @{ Name = "PlatformIO"; Command = "pio"; Args = "--version" }
)

foreach ($tool in $commands) {
  $resolved = Get-Command $tool.Command -ErrorAction SilentlyContinue
  if ($null -eq $resolved) {
    Write-Host ("[missing] {0} ({1})" -f $tool.Name, $tool.Command) -ForegroundColor Yellow
    continue
  }

  Write-Host ("[ok]      {0}: {1}" -f $tool.Name, $resolved.Source) -ForegroundColor Green
  & $tool.Command $tool.Args
}

Write-Host ""
Write-Host "Connected serial ports:"
Get-CimInstance Win32_SerialPort |
  Select-Object DeviceID, Name, PNPDeviceID |
  Format-Table -AutoSize

Write-Host ""
Write-Host "Python launcher versions:"
if (Get-Command py -ErrorAction SilentlyContinue) {
  py -0p
  Write-Host ""
  Write-Host "Known-good command prefix:" -ForegroundColor Cyan
  Write-Host "  py -3.12 -m platformio"
} else {
  Write-Host "[missing] py launcher" -ForegroundColor Yellow
}
