# CardputerZero layout: adds cz_layout.cpp.in to the library's 320x240 view and hooks it in. Runs after mui_extras.py.
import os

Import("env")

HERE = os.path.join(env.subst("$PROJECT_DIR"), "variants", "native", "RiV_cardputer-zero")
VIEW = os.path.join(env.subst("$PROJECT_DIR/.pio/libdeps/${PIOENV}/meshtastic-device-ui"), "source", "graphics", "TFT",
                    "TFTView_320x240.cpp")
MARK = "RIV CZ LAYOUT"


def read(p):
    with open(p, "r", encoding="utf-8", newline="") as f:
        return f.read().replace("\r\n", "\n")


def func_span(s, head):
    a = s.index(head)
    return a, s.index("\n}\n", a) + 1  # position of the closing brace


def at_end(s, head, code):
    _, b = func_span(s, head)
    return s[:b] + code + s[b:]


def swap_all(s, old, new, count):
    assert s.count(old) == count, "cz_layout: expected %d of: %s (found %d)" % (count, old, s.count(old))
    return s.replace(old, new)


# a changed layout needs a clean library copy: mui_extras.py does not give the same file when it runs a second time
if os.path.exists(VIEW):
    s = read(VIEW)
    if MARK not in s:
        head = "void TFTView_320x240::ui_set_active(lv_obj_t *b, lv_obj_t *p, lv_obj_t *tp)\n"
        layout = read(os.path.join(HERE, "cz_layout.cpp.in"))
        # the emoji board uses CZ_HD, so it goes in right before the code that opens it
        mark = "// beside the message box"
        assert layout.count(mark) == 1, "cz_layout: emoji button not found"
        layout = layout.replace(mark, read(os.path.join(HERE, "cz_emoji.cpp.in")) + mark)
        s = swap_all(s, head, layout + head, 1)
        s = at_end(s, head, "    rivCzActive(activePanel, activeMsgContainer);\n")
        s = at_end(s, "void TFTView_320x240::apply_hotfix(void)\n",
                   "    rivCzLayout();\n    buttonSize = CZ_CHAT_H;\n")
        s = at_end(s, "void TFTView_320x240::addNode(uint32_t nodeNum", "    rivCzNodeRow(p);\n")
        # a node row opens and closes with the compact heights
        s = swap_all(s, "lv_obj_set_height(currentPanel, 53);", "lv_obj_set_height(currentPanel, CZ_NODE_H);", 1)
        s = swap_all(s, "lv_obj_set_height(panel, 53);", "lv_obj_set_height(panel, CZ_NODE_H);", 1)
        s = swap_all(s, "lv_obj_set_height(panel, 142);", "rivCzNodeOpen(panel);", 1)
        s = swap_all(s, "bool isExpanded = (lv_obj_get_height(panel) > 60);",
                     "bool isExpanded = (lv_obj_get_height(panel) > CZ_NODE_H + 7);", 1)
        # after the library has put every Home icon on its own row
        loop_end = "if (hc && hc->class_p == &lv_button_class) lv_obj_add_flag(hc, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);\n    }\n"
        s = swap_all(s, loop_end, loop_end + "    rivCzHome();\n", 1)
        # wording that fits the 320x170 screen
        # the Reboot menu sits on the startup screen, which this display never draws: it is shown over the page instead
        s = swap_all(s, 'lv_screen_load_anim(objects.boot_screen, LV_SCR_LOAD_ANIM_FADE_IN, 1000, 0, false);',
                     'rivCzRebootMenu();', 1)
        # Home shows the Linux system's address (rivCzWlan); the node's own network status has none and wrote 0.0.0.0
        s = swap_all(s, '                lv_label_set_text(objects.home_wlan_label, buf);',
                     '                (void)buf; // rivCzWlan writes this label', 1)
        s = swap_all(s, '_("Modem Preset: %s")', '_("Preset: %s")', 4)
        s = swap_all(s, '_("Modem Preset: custom")', '_("Preset: custom")', 1)
        s = swap_all(s, '_p("%d of %d nodes online", nodeCount)', '"%d of %d online"', 1)
        s = swap_all(s, 'sprintf(buf, "(%d%%)", pct);', 'sprintf(buf, "%d%%", pct);', 1)
        with open(VIEW, "w", encoding="utf-8", newline=chr(10)) as f:
            f.write(s)
        print("cz_layout: patched " + VIEW)
else:
    print("cz_layout: TFTView_320x240.cpp not there yet, build again after the libraries are installed")
