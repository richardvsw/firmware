# CardputerZero input: makes the driver from the XIAO Deck driver (same navigation, Linux keyboard instead of the PCF8575)
# and stops the framebuffer driver from picking up input devices on its own (HDMI and IR showed up as mice)
import os

Import("env")

HERE = os.path.join(env.subst("$PROJECT_DIR"), "variants", "native", "RiV_cardputer-zero")
DECK = os.path.join(env.subst("$PROJECT_DIR"), "variants", "esp32s3", "diy", "RiV_xiao-s3-deck", "EncoderInputDriver.cpp.in")


def read(p):
    with open(p, "r", encoding="utf-8", newline="") as f:
        return f.read().replace("\r\n", "\n")


def write_if_changed(p, s):
    if not os.path.exists(p) or read(p) != s:
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w", encoding="utf-8", newline="\n") as f:
            f.write(s)
        print("cz_input: wrote " + p)


def cut(s, start, end, new):
    a = s.index(start)
    b = s.index(end, a)
    return s[:a] + new + s[b:]


def swap(s, old, new):
    assert s.count(old) == 1, "cz_input: anchor not found: " + old[:60]
    return s.replace(old, new)


s = read(DECK)
s = swap(s, "#include <Wire.h>\n", "")
# hardware section -> evdev keyboard; the focus highlight and everything after it is kept
s = cut(s, "// ---- RiV XIAO Deck: key matrix", "// focus highlight for the joystick", read(os.path.join(HERE, "cz_keys.cpp.in")))
s = swap(s, "        uint8_t c = dkQ[dkQTail];\n", "        uint32_t c = dkQ[dkQTail];\n")
s = swap(s, "        cur = c == '\\n' ? LV_KEY_ENTER : (c == 8 ? LV_KEY_BACKSPACE : c);\n", "        cur = c;\n")
s = swap(s, "        Wire.begin(I2C_SDA, I2C_SCL, 400000);\n        dkPcfWrite(0xFFFF);\n        dkReady = true;\n",
         "        czOpen();\n")
write_if_changed(os.path.join(env.subst("$PROJECT_DIR"), ".pio", "cz_EncoderInputDriver.cpp.in"), s)

FB = os.path.join(env.subst("$PROJECT_DIR/.pio/libdeps/${PIOENV}/meshtastic-device-ui"), "source", "graphics", "driver",
                  "FBDriver.cpp")
if os.path.exists(FB):
    f = read(FB)
    old = "    lv_evdev_discovery_start(discovery_cb, display);\n"
    if old in f:
        write_if_changed(FB, f.replace(old, "    // CardputerZero: the keyboard is opened by the input driver, no discovery\n"))
else:
    print("cz_input: FBDriver.cpp not there yet, build again after the libraries are installed")
