#!/bin/sh
# Adds the Meshtastic icon to the M5 launcher. Run on the device: sudo sh install.sh
# Undo: sudo sh install.sh remove
set -e
cd "$(dirname "$0")"
A=/usr/share/APPLaunch
if [ "$1" = remove ]; then
    rm -f $A/applications/riv-meshtastic.desktop $A/bin/riv-meshtastic $A/share/images/riv-meshtastic.png
    echo "removed"; exit 0
fi
# the system gets a stub; the real start script stays in the home folder, so changing it needs no sudo
mkdir -p $A/bin
printf '#!/bin/sh
exec /bin/sh /home/riv/meshtastic-test/launcher/riv-meshtastic
' > $A/bin/riv-meshtastic
chmod 755 $A/bin/riv-meshtastic
install -D -m 644 icon.png $A/share/images/riv-meshtastic.png
install -D -m 644 riv-meshtastic.desktop $A/applications/riv-meshtastic.desktop
echo "installed"
