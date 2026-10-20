Set-Location "D:\Hobby\Program\Meshtastic\firmware"; $pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
foreach ($e in @("RiV_mesh-tab-st7796","RiV_xiao-s3-tft-portrait-en-emoji","RiV_handheld-s3-st7789","RiV_meshnode-s3-joystick","RiV_meshnode-s3-4in-joystick")) {
  Remove-Item -Recurse -Force ".pio\libdeps\$e\meshtastic-device-ui", ".pio\libdeps\$e\lvgl" -ErrorAction SilentlyContinue
  "START $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v32_batch.txt
  & $pio run -e $e 2>&1 | Out-File -Encoding utf8 "build_v32_$e.log"
  "END $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v32_batch.txt
}
"ALL DONE" | Out-File -Append build_v32_batch.txt
