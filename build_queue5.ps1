Set-Location "D:\Hobby\Program\Meshtastic\firmware"; $pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
foreach ($e in @("RiV_meshnode-s3-joystick","RiV_handheld-s3-st7789","RiV_xiao-s3-tft-portrait-en-emoji")) {
  Remove-Item -Recurse -Force ".pio\libdeps\$e" -ErrorAction SilentlyContinue
  "START $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v26_batch.txt
  & $pio run -e $e 2>&1 | Out-File -Encoding utf8 "build_v26_$e.log"
  "END $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v26_batch.txt
}
"ALL DONE" | Out-File -Append build_v26_batch.txt
