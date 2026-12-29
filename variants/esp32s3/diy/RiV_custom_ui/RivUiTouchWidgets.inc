// Touch widgets (RIV_TOUCH). Included inside RivUi.cpp. Layout follows the approved 320x240 and 240x320 mockups; every
// position derives from the screen size, so one source builds both orientations.

// what a tap on a rectangle does
enum class Tap : uint8_t { Tab, Row, Back, OpenKeyboard, Char, Shift, Symbols, Erase, Send, Hide, ZoomIn, ZoomOut, Centre, Go, HomeCard, EmojiOpen, Emoji, EmojiPrev, EmojiNext, Letters };

struct Hit {
    int16_t x, y, w, h;
    Tap tap;
    int16_t arg;
};

std::vector<Hit> hits; // rebuilt every time the screen is drawn
bool keyboardOpen = false, shiftOn = false, symbolsOn = false, emojiOpen = false;
int emojiPage = 0;

bool portrait()
{
    return H > W;
}

void addHit(int x, int y, int w, int h, Tap tap, int arg = 0)
{
    hits.push_back({(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, tap, (int16_t)arg});
}

void mainFont(OLEDDisplay *d)
{
    d->setFont(FONT_MEDIUM_LOCAL);
    d->setTextAlignment(TEXT_ALIGN_LEFT);
    d->setColor(WHITE);
    textHeight = 19;
}

void centred(OLEDDisplay *d, int cx, int y, const std::string &s, bool bold = false)
{
    text(d, cx - textWidth(d, s) / 2, y, s, bold);
}

// a filled button with its own colour area
void button(OLEDDisplay *d, int x, int y, int w, int h, const std::string &label, Tap tap, uint16_t fg = FG, uint16_t bg = KEY)
{
    area(x, y, w, h, fg, bg);
    mainFont(d);
    centred(d, x + w / 2, y + (h - 19) / 2, label, true);
    addHit(x, y, w, h, tap);
}

// a title starting with "< " gets a Back button
void header(OLEDDisplay *d, const std::string &title, const std::string &status)
{
    const bool back = title.rfind("< ", 0) == 0;
    area(0, 0, W, 28, DIM, HDR);
    smallFont(d);
    const int sw = textWidth(d, status);
    text(d, W - 8 - sw, 8, status);
    int x = 8;
    if (back) {
        button(d, 2, 2, 62, 24, "< Back", Tap::Back);
        x = 72;
    }
    mainFont(d);
    const std::string t = fit(d, back ? title.substr(2) : title, W - x - sw - 18);
    area(x - 2, 0, textWidth(d, t) + 6, 28, GREEN, HDR);
    text(d, x, 5, t, true);
}

void tabBar(OLEDDisplay *d)
{
    const char *const names[] = {"Home", "Nodes", "Chats", "Map", portrait() ? "Set" : "Settings"};
    const int tw = W / 5, th = H - TABS_Y;
    area(0, TABS_Y, W, th, DIM, HDR);
    const int active = activeTab();
    area(active * tw + 2, TABS_Y + 2, tw - 4, th - 4, BLACK, GREEN);
    mainFont(d);
    for (int i = 0; i < 5; i++) {
        centred(d, i * tw + tw / 2, TABS_Y + (th - 19) / 2, names[i]);
        addHit(i * tw, TABS_Y, tw, th, Tap::Tab, i);
    }
}

// one list row; index >= 0 makes it open that entry when tapped
void row(OLEDDisplay *d, int slot, const std::string &left, const std::string &right, bool selected, uint16_t leftColor = FG,
         int index = -1)
{
    (void)selected; // touch screens show no highlight
    const int y = ROW_Y + slot * ROW_STEP;
    smallFont(d);
    const int rw = right.empty() ? 0 : textWidth(d, right);
    area(4, y, W - 8, ROW_H, leftColor, CARD);
    if (rw) {
        area(W - 14 - rw, y, rw + 10, ROW_H, DIM, CARD);
        text(d, W - 10 - rw, y + (ROW_H - 13) / 2, right);
    }
    mainFont(d);
    text(d, 12, y + (ROW_H - 19) / 2, fit(d, left, W - 30 - rw));
    if (index >= 0)
        addHit(4, y, W - 8, ROW_STEP, Tap::Row, index);
}

struct Item {
    std::string left, right;
    uint16_t color;
};

void itemList(OLEDDisplay *d, const std::vector<Item> &items, ListState &state)
{
    state.clamp(items.size());
    for (int i = 0; i < ROWS && state.top + i < (int)items.size(); i++) {
        const Item &it = items[state.top + i];
        row(d, i, it.left, it.right, false, it.color, state.top + i);
    }
}
