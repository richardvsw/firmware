param($e)
Set-Location "D:\Hobby\Program\Meshtastic\firmware"; $pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
"START $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_one.txt
& $pio run -e $e 2>&1 | Out-File -Encoding utf8 "build_$e.log"
"END $e $(Get-Date -Format HH:mm:ss)" | Out-File -Append build_one.txt
