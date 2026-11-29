#!/bin/bash
# Meshtastic MUI for the M5 Cardputer Zero: installs and updates the app.
# The released install.sh and the update.sh inside the app are this same file, made by make_release.py.
#
#   curl -fsSL <release>/install.sh | bash      install, or update an installed copy
#   bash update.sh check                        is there a newer release?
#   bash update.sh apply                        download, verify and switch to it
#   bash update.sh rollback                     go back to the previous app
#
# Nothing is installed unless the release's manifest carries a good signature from the key below and the
# download matches the manifest. Settings, chats, voice notes and maps are outside the app folder.

URL_DEFAULT='@RELEASE_URL@'
PUBKEY='@PUBLIC_KEY@'
NAME=riv-meshtastic-cz
FORMAT=1

say() { printf '%s\n' "$*"; }

# the app reads "key=value" lines from check, apply and rollback
result() {
    say "status=$1"
    shift
    say "message=$*"
}

fail() {
    result error "$*"
    exit 1
}

cleanup() {
    [ -n "$TMP" ] && rm -rf "$TMP"
    [ -n "$LOCKED" ] && rmdir "$BASE/.lock" 2>/dev/null
}

lock() {
    mkdir -p "$BASE" || fail "cannot create $BASE"
    # a lock left by a power cut is not kept for ever
    find "$BASE/.lock" -maxdepth 0 -mmin +30 -exec rmdir {} \; 2>/dev/null
    mkdir "$BASE/.lock" 2>/dev/null || fail "another install or update is running"
    LOCKED=1
}

value() { sed -n "s/^$1=//p" "$2" | head -n 1; }

installed_build() {
    local b=""
    [ -f "$BASE/app/VERSION" ] && b=$(value build "$BASE/app/VERSION")
    say "${b:-0}"
}

fetch() { # url file
    curl -fsSL --retry 2 --connect-timeout 20 --max-time 900 -o "$2" "$1"
}

# downloads the manifest and refuses it unless the signature is good; sets BUILD DATE FILE SIZE SHA PACKAGES NOTES
read_release() {
    case "$PUBKEY" in @*) fail "this copy has no release key: use the released install.sh" ;; esac
    TMP=$(mktemp -d) || fail "no temporary folder"
    fetch "$URL/manifest" "$TMP/manifest" && fetch "$URL/manifest.sig" "$TMP/manifest.sig" ||
        fail "could not reach the release, check the internet connection"
    printf -- '-----BEGIN PUBLIC KEY-----\n%s\n-----END PUBLIC KEY-----\n' "$PUBKEY" >"$TMP/release.pub"
    openssl pkeyutl -verify -pubin -inkey "$TMP/release.pub" -rawin -in "$TMP/manifest" \
        -sigfile "$TMP/manifest.sig" >/dev/null 2>&1 ||
        fail "the release could not be verified, nothing was changed (it may be in the middle of being replaced, try later)"
    [ "$(value format "$TMP/manifest")" = "$FORMAT" ] ||
        fail "this release needs a newer installer: run the install command again in a terminal"
    [ "$(value name "$TMP/manifest")" = "$NAME" ] || fail "this release is for another app"
    BUILD=$(value build "$TMP/manifest")
    DATE=$(value date "$TMP/manifest")
    FILE=$(value file "$TMP/manifest")
    SIZE=$(value size "$TMP/manifest")
    SHA=$(value sha256 "$TMP/manifest")
    PACKAGES=$(value packages "$TMP/manifest")
    NOTES=$(value notes "$TMP/manifest")
    [[ $BUILD =~ ^[0-9]{12}$ && $SIZE =~ ^[0-9]+$ && $SHA =~ ^[0-9a-f]{64}$ ]] || fail "the release description is damaged"
    [[ $FILE =~ ^[A-Za-z0-9._-]+$ && $PACKAGES =~ ^[a-z0-9.+\ -]*$ ]] || fail "the release description is damaged"
}

release_lines() {
    say "current=$(installed_build)"
    say "latest=$BUILD"
    say "date=$DATE"
    say "size=$SIZE"
    say "notes=$NOTES"
}

missing_packages() {
    local p
    for p in $PACKAGES; do
        dpkg-query -W -f='${Status}' "$p" 2>/dev/null | grep -q 'install ok installed' || printf '%s ' "$p"
    done
}

# downloads and unpacks the release beside the running app, which is not touched yet
stage() {
    local free
    free=$(df -Pk "$BASE" | awk 'NR==2 {print $4}')
    [ "$free" -gt 250000 ] || fail "not enough free space (250 MB is needed)"
    fetch "$URL/$FILE" "$BASE/.download" || { rm -f "$BASE/.download"; fail "the download stopped, nothing was changed"; }
    if [ "$(stat -c %s "$BASE/.download")" != "$SIZE" ] ||
        [ "$(sha256sum "$BASE/.download" | cut -d' ' -f1)" != "$SHA" ]; then
        rm -f "$BASE/.download"
        fail "the download does not match the release, nothing was changed"
    fi
    rm -rf "$BASE/app.new"
    mkdir "$BASE/app.new" && tar -xzf "$BASE/.download" -C "$BASE/app.new" --no-same-owner ||
        fail "could not unpack the download"
    rm -f "$BASE/.download"
    [ "$(value build "$BASE/app.new/VERSION")" = "$BUILD" ] || fail "the download does not match the release"
}

can_load() {
    ! LD_LIBRARY_PATH="$BASE/app.new/lib" ldd "$BASE/app.new/meshtasticd" 2>&1 | grep -q 'not found'
}

# one previous app is kept; start.sh goes back to it if the new one fails to start
switch_over() {
    rm -rf "$BASE/app.prev"
    if [ -d "$BASE/app" ]; then
        mv "$BASE/app" "$BASE/app.prev" || fail "could not set the old app aside"
        : >"$BASE/app.new/.trial"
    fi
    if ! mv "$BASE/app.new" "$BASE/app"; then
        mv "$BASE/app.prev" "$BASE/app"
        fail "could not switch to the new app"
    fi
}

do_check() {
    read_release
    release_lines
    if [ "$BUILD" -gt "$(installed_build)" ]; then
        result available "a newer version is ready"
    else
        result uptodate "you have the latest version"
    fi
}

do_apply() {
    [ -d "$BASE/app" ] || fail "the app is not installed in $BASE"
    lock
    read_release
    release_lines
    if [ "$BUILD" -le "$(installed_build)" ]; then
        result uptodate "you have the latest version"
        return
    fi
    [ -z "$(missing_packages)" ] || fail "this update needs system packages: run the install command in a terminal"
    stage
    can_load || fail "this update needs system libraries: run the install command in a terminal"
    switch_over
    result updated "restart the app to use the new version"
}

do_rollback() {
    lock
    [ -d "$BASE/app.prev" ] || fail "there is no previous version to go back to"
    rm -rf "$BASE/app.failed"
    mv "$BASE/app" "$BASE/app.failed" && mv "$BASE/app.prev" "$BASE/app" || fail "could not go back"
    mv "$BASE/app.failed" "$BASE/app.prev"
    rm -f "$BASE/app/.trial" "$BASE/app.prev/.trial"
    result updated "restart the app to use the previous version"
}

check_device() {
    [ "$(id -u)" != 0 ] || fail "run this as your normal user, not with sudo (it asks for sudo when needed)"
    [ "$(uname -m)" = aarch64 ] || fail "this app is for the Cardputer Zero (64-bit ARM), this system is $(uname -m)"
    # read in subshells: os-release has a NAME of its own, which must not replace ours
    local codename system
    codename=$(. /etc/os-release && printf '%s' "$VERSION_CODENAME")
    system=$(. /etc/os-release && printf '%s' "$PRETTY_NAME")
    [ "$codename" = trixie ] || fail "this app is built for Debian 13 (trixie), this system is ${system:-unknown}"
    [ -e /dev/fb0 ] || fail "no screen found (/dev/fb0)"
    [ -e /dev/spidev0.1 ] || say "warning: the LoRa radio is not visible (/dev/spidev0.1): check that SPI is on and the cap is fitted"
    local g
    for g in video input spi gpio i2c; do
        id -nG | tr ' ' '\n' | grep -qx "$g" || say "warning: your user is not in the \"$g\" group"
    done
}

install_packages() {
    local need
    need=$(missing_packages)
    [ -n "$need" ] || return 0
    say "These system packages are needed: $need"
    say "They are installed with apt. sudo may ask for your password."
    # stdin is the downloaded script, so apt asks on the terminal itself
    sudo apt-get update </dev/tty && sudo apt-get install $need </dev/tty || fail "the packages were not installed"
}

first_settings() {
    mkdir -p "$BASE/data" "$BASE/voice/notes"
    [ -f "$BASE/config.yaml" ] && return
    local event
    event=$(awk '/^N: Name=/ {kb = index($0, "tca8418") > 0} /^H: Handlers=/ && kb {
        for (i = 1; i <= NF; i++) if ($i ~ /event[0-9]+/) {sub(/.*=/, "", $i); print $i; exit}}' /proc/bus/input/devices)
    cp "$BASE/app/config.yaml" "$BASE/config.yaml"
    if [ -n "$event" ]; then
        sed -i "s|KeyboardDevice: .*|KeyboardDevice: /dev/input/$event|" "$BASE/config.yaml"
    else
        say "warning: the built-in keyboard was not found, check KeyboardDevice in $BASE/config.yaml"
    fi
}

add_launcher_icon() {
    local A=/usr/share/APPLaunch
    if [ ! -d $A ]; then
        say "The M5 launcher was not found. Start the app with: sh $BASE/app/start.sh"
        return
    fi
    say "Adding the Meshtastic icon to the launcher. sudo may ask for your password."
    printf '#!/bin/sh\nexec /bin/sh "%s/app/start.sh"\n' "$BASE" >"$TMP/stub"
    sudo sh -c 'set -e
        install -D -m 755 "$1" "$2/bin/riv-meshtastic"
        install -D -m 644 "$3/icon.png" "$2/share/images/riv-meshtastic.png"
        install -D -m 644 "$3/riv-meshtastic.desktop" "$2/applications/riv-meshtastic.desktop"' \
        sh "$TMP/stub" $A "$BASE/app" </dev/tty ||
        say "warning: the icon was not added. Start the app with: sh $BASE/app/start.sh"
}

do_install() {
    local system=1
    [ "$RIV_SKIP_SYSTEM" = 1 ] && system="" # for testing: no packages, no launcher icon
    [ -n "$system" ] && check_device
    command -v curl >/dev/null && command -v openssl >/dev/null || fail "curl and openssl are needed"
    lock
    read_release
    [ -n "$system" ] && install_packages
    if [ "$BUILD" -le "$(installed_build)" ]; then
        say "The latest version ($DATE) is already installed in $BASE."
    else
        say "Downloading version $DATE ($((SIZE / 1000000)) MB)..."
        stage
        [ -z "$system" ] || can_load || fail "some system libraries are still missing, nothing was changed"
        switch_over
    fi
    first_settings
    [ -n "$system" ] && add_launcher_icon
    say ""
    say "Installed in $BASE. Open Meshtastic from the launcher; hold Esc for 3 s to quit."
    say "On a first start, choose your LoRa region in Settings."
    result installed "version $DATE"
}

main() {
    local mode=${1:-install} here
    URL=${RIV_URL:-$URL_DEFAULT}
    here=""
    [ -f "${BASH_SOURCE[0]}" ] && here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
    if [ -n "$RIV_DIR" ]; then
        BASE=$RIV_DIR
    elif [ -n "$here" ] && [ -f "$here/VERSION" ]; then
        BASE=$(dirname "$here") # run from inside an installed app
    else
        BASE=$HOME/riv-meshtastic
    fi
    case "$BASE" in /*) ;; *) fail "the install folder must be a full path" ;; esac
    case "$BASE" in *\"* | *\$* | *\`*) fail "the install folder name has characters that are not allowed" ;; esac
    trap cleanup EXIT
    trap '' PIPE # the app that asked may be closed before the answer
    trap 'exit 130' INT TERM HUP
    case "$mode" in
    install) do_install ;;
    check) do_check ;;
    apply) do_apply ;;
    rollback) do_rollback ;;
    *) fail "unknown command: $mode (install, check, apply, rollback)" ;;
    esac
}

# everything is inside functions: a download cut short runs nothing
main "$@"; exit
