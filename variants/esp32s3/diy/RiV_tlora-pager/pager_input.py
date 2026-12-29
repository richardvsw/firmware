# Pager input: makes the driver from the XIAO Deck driver (same navigation, wheel and TCA8418 keyboard instead of the
# PCF8575 matrix). patch_joystick.py installs the result (custom_riv_joy_driver), then mui_extras.py adds its parts.
import os

Import("env")

ROOT = env.subst("$PROJECT_DIR")
HERE = os.path.join(ROOT, "variants", "esp32s3", "diy", "RiV_tlora-pager")
DECK = os.path.join(ROOT, "variants", "esp32s3", "diy", "RiV_xiao-s3-deck", "EncoderInputDriver.cpp.in")


def read(p):
    with open(p, "r", encoding="utf-8", newline="") as f:
        return f.read().replace("\r\n", "\n")


def cut(s, start, end, new):
    a = s.index(start)
    b = s.index(end, a)
    return s[:a] + new + s[b:]


def swap(s, old, new):
    assert s.count(old) == 1, "pager_input: anchor not found: " + old[:60]
    return s.replace(old, new)


# the wheel steps through the page in order; on the message box of a chat it scrolls the messages first
WHEEL = """static void pgWheel(lv_indev_data_t *data, bool back)
{
    lv_group_t *g = lv_group_get_default();
    lv_obj_t *f = g ? lv_group_get_focused(g) : NULL;
    if (f && (f == joyMessageInput || joyChatScrolling) && joyChatNavigate(f, back, !back))
        return;
    bool inChats = joyChatsPanel && f && lv_obj_get_parent(f) == joyChatsPanel; // that list is built bottom to top
    data->enc_diff = (back != inChats) ? -1 : 1;
}

"""

s = read(DECK)
# hardware section -> wheel and keyboard; the focus highlight and everything after it is kept
s = cut(s, "// ---- RiV XIAO Deck: key matrix", "// focus highlight for the joystick",
        read(os.path.join(HERE, "pager_keys.cpp.in")))
s = swap(s, "        uint8_t c = dkQ[dkQTail];\n", "        uint32_t c = dkQ[dkQTail];\n")
s = swap(s, "        cur = c == '\\n' ? LV_KEY_ENTER : (c == 8 ? LV_KEY_BACKSPACE : c);\n", "        cur = c;\n")
s = swap(s, "        Wire.begin(I2C_SDA, I2C_SCL, 400000);\n        dkPcfWrite(0xFFFF);\n        dkReady = true;\n",
         "        pgOpen();\n")
s = swap(s, "EncoderInputDriver::EncoderInputDriver(void) {}\n", WHEEL + "EncoderInputDriver::EncoderInputDriver(void) {}\n")
s = swap(s, "                joyNavigate(data, action == TB_ACTION_UP, action == TB_ACTION_DOWN, action == TB_ACTION_LEFT,\n"
            "                            action == TB_ACTION_RIGHT);\n",
         "                pgWheel(data, action == TB_ACTION_UP);\n")
# a joystick repeats four times a second at most; wheel clicks must not be held back that long
s = swap(s, "millis() > lastPressed + 250", "millis() > lastPressed + 30")

out = os.path.join(ROOT, ".pio", "pager_EncoderInputDriver.cpp.in")
if not os.path.exists(out) or read(out) != s:
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(s)
    print("pager_input: wrote " + out)
