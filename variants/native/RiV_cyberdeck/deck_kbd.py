# Physical keyboard on X11: after a screen timeout or the lock screen, the input focus can stay on a hidden
# object (blank screen button, PIN pad), so typed keys vanish. In an open chat, give it back to the message box.
# Also keeps the button beside the message box visible and makes it an emoji button.
import glob
import os

Import("env")

# The clock and Wi-Fi belong to the Linux system, not to the node's own settings
HOST_HEAD = """#if defined(USE_X11) // riv_deck_host
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <linux/wireless.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

// the deck has a real keyboard, so the button beside the message box is for emoji: it opens the extras' emoji page,
// also with the on-screen keyboard switched off (the stock handler hides the keyboard again in that case)
extern "C" void emoji_board_key(void);

static void rivDeckEmojiOpen(lv_event_t *)
{
    lv_group_focus_obj(objects.message_input_area);
    emoji_board_key();
}

static void rivDeckEmojiButton(void)
{
    static bool done = false;
    lv_obj_t *button = objects.keyboard_button_0;
    if (done || !button)
        return;
    done = true;
    lv_obj_set_style_bg_image_src(button, NULL, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *face = lv_label_create(button);
    lv_label_set_text(face, "\\xF0\\x9F\\x98\\x80");
    lv_obj_set_style_text_font(face, &ui_font_montserrat_14, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_center(face);
    while (lv_obj_get_event_count(button))
        lv_obj_remove_event(button, 0);
    lv_obj_add_event_cb(button, rivDeckEmojiOpen, LV_EVENT_CLICKED, NULL);
}

static void rivDeckHost(void)
{
    static uint32_t last = 0;
    if (lv_tick_get() - last < 2000)
        return;
    last = lv_tick_get();
    if (getenv("TZ")) { // no TZ: localtime follows /etc/localtime
        unsetenv("TZ");
        tzset();
    }
    char ip[INET_ADDRSTRLEN] = "";
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list) == 0) {
        for (struct ifaddrs *i = list; i; i = i->ifa_next)
            if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && strncmp(i->ifa_name, "wlan", 4) == 0) {
                inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, ip, sizeof(ip));
                break;
            }
        freeifaddrs(list);
    }
    const char *shown = ip[0] ? ip : "no Wi-Fi";
    if (objects.home_wlan_label && strcmp(lv_label_get_text(objects.home_wlan_label), shown) != 0)
        lv_label_set_text(objects.home_wlan_label, shown);

    char name[IW_ESSID_MAX_SIZE + 1] = "";
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s >= 0) {
        struct iwreq ask;
        memset(&ask, 0, sizeof(ask));
        strncpy(ask.ifr_name, "wlan0", sizeof(ask.ifr_name) - 1);
        ask.u.essid.pointer = name;
        ask.u.essid.length = IW_ESSID_MAX_SIZE;
        if (ioctl(s, SIOCGIWESSID, &ask) != 0)
            name[0] = 0;
        close(s);
    }
    char ssid[IW_ESSID_MAX_SIZE + 12];
    snprintf(ssid, sizeof(ssid), "WiFi: %s", name[0] ? name : "off");
    if (objects.basic_settings_wifi_label && strcmp(lv_label_get_text(objects.basic_settings_wifi_label), ssid) != 0)
        lv_label_set_text(objects.basic_settings_wifi_label, ssid);
}
#endif

"""

MARK = "riv_deck_focus"
HOOK = """
#if defined(USE_X11) // riv_deck_focus
    rivDeckHost();
    rivDeckEmojiButton();
    if (activePanel == objects.messages_panel && lv_screen_active() == objects.main_screen) {
        lv_group_t *group = lv_group_get_default();
        lv_obj_t *focused = group ? lv_group_get_focused(group) : NULL;
        if (group && (!focused || !lv_obj_is_visible(focused)))
            lv_group_focus_obj(objects.message_input_area);

        // the extras size the chat input row from the screen width, not the panel's: the button ends up covered
        lv_obj_t *button = objects.keyboard_button_0;
        lv_area_t panel;
        lv_obj_get_coords(objects.messages_panel, &panel);
        int32_t over = LV_MAX(0, panel.x2 - (lv_display_get_horizontal_resolution(NULL) - 1));
        int32_t width = lv_obj_get_width(objects.messages_panel) - over - lv_obj_get_width(button) - 24;
        if (width > 80 && lv_obj_get_width(objects.message_input_area) != width) {
            lv_obj_set_width(objects.message_input_area, width);
            lv_obj_set_x(button, -6 - over);
            lv_obj_move_foreground(button);
        }
    }
#endif
"""

pattern = os.path.join(env.subst("$PROJECT_LIBDEPS_DIR"), env.subst("$PIOENV"), "*", "source", "graphics", "TFT",
                       "TFTView_320x240.cpp")
files = glob.glob(pattern)
assert files, "deck_kbd: TFTView_320x240.cpp not found"
with open(files[0], encoding="utf-8") as f:
    source = f.read()
if MARK not in source:
    head = "void TFTView_320x240::task_handler(void)\n{"
    assert source.count(head) == 1, "deck_kbd: task_handler not found"
    with open(files[0], "w", encoding="utf-8") as f:
        source = source.replace(head, HOST_HEAD + head + HOOK)
        # the stock code writes the node's own network status here (0.0.0.0)
        own = "lv_label_set_text(objects.home_wlan_label, buf);"
        assert own in source, "deck_kbd: Wi-Fi label not found"
        source = source.replace(own, "(void)buf; // rivDeckHost writes this label")
        f.write(source)
    print("deck_kbd: keyboard, chat row, host clock and Wi-Fi added")
