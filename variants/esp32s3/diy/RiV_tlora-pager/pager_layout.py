# Pager layout: adds pager_layout.cpp.in to the library's 320x240 view and hooks it in. Runs after mui_extras.py.
import os

Import("env")

HERE = os.path.join(env.subst("$PROJECT_DIR"), "variants", "esp32s3", "diy", "RiV_tlora-pager")
VIEW = os.path.join(env.subst("$PROJECT_DIR/.pio/libdeps/${PIOENV}/meshtastic-device-ui"), "source", "graphics", "TFT",
                    "TFTView_320x240.cpp")
MARK = "RIV PAGER LAYOUT"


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
    assert s.count(old) == count, "pager_layout: expected %d of: %s (found %d)" % (count, old, s.count(old))
    return s.replace(old, new)


# a changed layout needs a clean library copy: mui_extras.py does not give the same file when it runs a second time
if os.path.exists(VIEW):
    s = read(VIEW)
    if MARK not in s:
        head = "void TFTView_320x240::ui_set_active(lv_obj_t *b, lv_obj_t *p, lv_obj_t *tp)\n"
        s = swap_all(s, head, read(os.path.join(HERE, "pager_layout.cpp.in")) + head, 1)
        s = at_end(s, head, "    rivPgActive(activePanel, activeMsgContainer);\n")
        s = at_end(s, "void TFTView_320x240::apply_hotfix(void)\n",
                   "    rivPgLayout();\n    buttonSize = PG_CHAT_H;\n")
        s = at_end(s, "void TFTView_320x240::addNode(uint32_t nodeNum", "    rivPgNodeRow(p);\n")
        # a node row opens and closes with the compact heights
        s = swap_all(s, "lv_obj_set_height(currentPanel, 53);", "lv_obj_set_height(currentPanel, PG_NODE_H);", 1)
        s = swap_all(s, "lv_obj_set_height(panel, 53);", "lv_obj_set_height(panel, PG_NODE_H);", 1)
        s = swap_all(s, "lv_obj_set_height(panel, 142);", "rivPgNodeOpen(panel);", 1)
        s = swap_all(s, "bool isExpanded = (lv_obj_get_height(panel) > 60);",
                     "bool isExpanded = (lv_obj_get_height(panel) > PG_NODE_H + 7);", 1)
        # after the library has put every Home icon on its own row
        loop_end = "if (hc && hc->class_p == &lv_button_class) lv_obj_add_flag(hc, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);\n    }\n"
        s = swap_all(s, loop_end, loop_end + "    rivPgHome();\n", 1)
        with open(VIEW, "w", encoding="utf-8", newline=chr(10)) as f:
            f.write(s)
        print("pager_layout: patched " + VIEW)
else:
    print("pager_layout: TFTView_320x240.cpp not there yet, build again after the libraries are installed")
