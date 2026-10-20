Set-Location "D:\Hobby\Program\Meshtastic\firmware"; $pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
$e = "RiV_handheld-s3-st7789"
Remove-Item -Recurse -Force ".pio\libdeps\$e\meshtastic-device-ui", ".pio\libdeps\$e\lvgl" -ErrorAction SilentlyContinue
"START $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v31_batch.txt
& $pio run -e $e 2>&1 | Out-File -Encoding utf8 "build_v31_$e.log"
"END $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v31_batch.txt
