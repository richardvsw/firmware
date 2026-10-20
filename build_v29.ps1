Set-Location "D:\Hobby\Program\Meshtastic\firmware"; $pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
$e = "RiV_mesh-tab-st7796"
Remove-Item -Recurse -Force ".pio\libdeps\$e\meshtastic-device-ui", ".pio\libdeps\$e\lvgl" -ErrorAction SilentlyContinue
"START $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v29_batch.txt
& $pio run -e $e 2>&1 | Out-File -Encoding utf8 "build_v29_$e.log"
"END $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_v29_batch.txt
