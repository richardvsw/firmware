#!/bin/sh
# Starts the installed app. The M5 launcher runs this and takes the screen back when it ends. Hold Esc for 3 s to quit.
# Folders: this script and the app are in <base>/app; settings, chats, maps and voice notes stay in <base>.
PATH=$PATH:/usr/sbin:/sbin # i2cget and i2cset live here
APP=$(cd "$(dirname "$0")" && pwd) || exit 1
BASE=$(dirname "$APP")
cd "$BASE" || exit 1
pgrep -x meshtasticd >/dev/null && { echo "meshtasticd is already running"; exit 1; }
echo 1 > /sys/class/leds/ext_5v_out/brightness
echo 80 > /sys/class/backlight/backlight/brightness
# PI4IOE5V6408 at 0x43, P0 high (upstream preset note); the other pins keep their state
bits() { v=$(i2cget -y 1 0x43 $1) && i2cset -y 1 0x43 $1 $(printf '0x%02x' $(( (v $2) & 0xff ))); }
bits 0x05 "| 1" && bits 0x03 "| 1" && bits 0x07 "& ~1" || echo "expander at 0x43 not set"
mkdir -p data voice/notes # the app reads the voice settings and kept notes in voice/
# voice notes: a helper that lives as long as the app
RIV_VOICE_SETTINGS="$BASE/voice/settings.cfg" python3 "$APP/voice/voice_rx.py" data/prefs "$BASE/voice/notes" > voice.log 2>&1 &
VOICE=$!
trap 'kill $VOICE 2>/dev/null' EXIT
trap 'exit 143' INT TERM HUP
began=$(cut -d. -f1 /proc/uptime) # seconds since boot: the clock may be set while the app runs
LD_LIBRARY_PATH="$APP/lib" "$APP/meshtasticd" -c config.yaml -d data > run.log 2>&1
status=$?
echo 80 > /sys/class/backlight/backlight/brightness
# the first start after an update: an app that dies at once is swapped for the previous one
if [ -f "$APP/.trial" ]; then
    ran=$(( $(cut -d. -f1 /proc/uptime) - began ))
    if [ $status -ne 0 ] && [ $ran -lt 30 ] && [ -d "$BASE/app.prev" ]; then
        echo "the new version stopped after $ran s (status $status), going back" > update.log
        cp run.log update-failed.log
        kill $VOICE 2>/dev/null
        rm -rf "$BASE/app.failed"
        if mv "$APP" "$BASE/app.failed" && mv "$BASE/app.prev" "$BASE/app"; then
            exec /bin/sh "$BASE/app/start.sh"
        fi
    else
        rm -f "$APP/.trial"
    fi
fi
exit $status
