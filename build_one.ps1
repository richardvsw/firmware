Set-Location "D:\Hobby\Program\Meshtastic\firmware"; $pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
foreach ($e in @("RiV_xiao-s3-tft-portrait-en-emoji","RiV_mesh-tab-st7796")) {
  Remove-Item -Recurse -Force ".pio\libdeps\$e" -ErrorAction SilentlyContinue
  "START $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v22_batch.txt
  & $pio run -e $e 2>&1 | Out-File -Encoding utf8 "build_v22_$e.log"
  "END $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v22_batch.txt
}
"ALL DONE" | Out-File -Append build_v22_batch.txt
