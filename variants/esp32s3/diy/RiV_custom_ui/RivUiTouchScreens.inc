// Touch screens and touch input (RIV_TOUCH). Included inside RivUi.cpp after the shared logic.

// row sizes depend on the page and the orientation
void layoutFor(OLEDDisplay *d)
{
    W = d->getWidth();
    H = d->getHeight();
    TABS_Y = H - 40;
    ROW_Y = 30;
    if (!portrait()) {
        ROW_STEP = 34;
        ROW_H = 32;
    } else if (page == Page::Nodes) {
        ROW_STEP = 41;
        ROW_H = 39;
    } else {
        ROW_STEP = 42;
        ROW_H = 40;
    }
    ROWS = (TABS_Y - ROW_Y) / ROW_STEP;
}

void homeLine(OLEDDisplay *d, int y, int h, const std::string &left, const std::string &right, uint16_t color, Tap tap, int arg)
{
    smallFont(d);
    const int rw = textWidth(d, right);
    area(4, y, W - 8, h, color, CARD);
    area(W - 14 - rw, y, rw + 10, h, DIM, CARD);
    text(d, W - 10 - rw, y + (h - 13) / 2, right);
    mainFont(d);
    text(d, 12, y + (h - 19) / 2, fit(d, left, W - 30 - rw));
    addHit(4, y, W - 8, h, tap, arg);
}

// what the MQTT-only device needs to know instead of radio figures
std::string wifiState()
{
    if (!config.network.wifi_enabled)
        return "off";
#if HAS_WIFI
    return isWifiAvailable() && WiFi.status() == WL_CONNECTED ? "connected" : "not connected";
#else
    return "not available";
#endif
}

std::string mqttState()
{
    if (!moduleConfig.mqtt.enabled)
        return "off";
#if !MESHTASTIC_EXCLUDE_MQTT
    if (moduleConfig.mqtt.proxy_to_client_enabled)
        return "via phone";
    return mqtt && mqtt->isConnectedDirectly() ? "connected" : "not connected";
#else
    return "not available";
#endif
}

void drawHome(OLEDDisplay *d)
{
    header(d, "Meshtastic", statusText());

    const int cardH = portrait() ? 66 : 52;
    area(4, 32, W - 8, cardH, FG, CARD);
    d->setFont(FONT_LARGE_LOCAL);
    d->setTextAlignment(TEXT_ALIGN_LEFT);
    d->setColor(WHITE);
    const std::string name = owner.long_name[0] ? owner.long_name : "Meshtastic";
    if (graphics::EmoteRenderer::analyzeLine(d, name.c_str(), 0, emoteSet().data(), emoteSet().size()).hasEmote) {
        mainFont(d);
        text(d, 12, 38, fit(d, name, W - 26), true);
    } else {
        d->drawString(12, 33, fit(d, name, W - 26).c_str());
    }
    char id[16];
    snprintf(id, sizeof(id), "!%08x", (unsigned)nodeDB->getNodeNum());
    const std::string channel = channelName(channels.getPrimaryIndex());
    mainFont(d);
    area(4, 61, W - 8, cardH - 29, DIM, CARD);
    if (portrait()) {
        text(d, 12, 61, id);
        text(d, 12, 78, fit(d, channel, W - 24));
    } else {
        text(d, 12, 62, fit(d, std::string(id) + "  -  " + channel, W - 24));
    }
    addHit(4, 32, W - 8, cardH, Tap::HomeCard);

    char nodes[32], fresh[24];
    snprintf(nodes, sizeof(nodes), "%u of %u", (unsigned)nodeDB->getNumOnlineMeshNodes(), (unsigned)nodeDB->getNumMeshNodes());
    snprintf(fresh, sizeof(fresh), "%d unread", totalUnread());
    if (portrait()) {
        homeLine(d, 104, 40, "Nodes online", nodes, GREEN, Tap::Tab, 1);
        homeLine(d, 148, 40, "Messages", fresh, AMBER, Tap::Tab, 2);
        homeLine(d, 192, 40, "Wi-Fi", wifiState(), FG, Tap::Go, (int)Page::SetNetwork);
        homeLine(d, 236, 40, "MQTT", mqttState(), FG, Tap::Go, (int)Page::RfMonitor);
    } else {
        homeLine(d, 88, 34, "Nodes online", nodes, GREEN, Tap::Tab, 1);
        homeLine(d, 126, 34, "Messages", fresh, AMBER, Tap::Tab, 2);
        homeLine(d, 164, 15 + 18, "Wi-Fi " + wifiState(), "MQTT " + mqttState(), FG, Tap::Go, (int)Page::RfMonitor);
    }
    tabBar(d);
}

void drawNodes(OLEDDisplay *d)
{
    const auto nodes = sortedNodes();
    char count[24];
    snprintf(count, sizeof(count), "%u/%u", (unsigned)nodeDB->getNumOnlineMeshNodes(), (unsigned)nodeDB->getNumMeshNodes());
    header(d, "Nodes", count);
    nodeList.clamp(nodes.size());

    if (nodes.empty())
        row(d, 0, "No other nodes yet", "", false, DIM);
    for (int i = 0; i < ROWS && nodeList.top + i < (int)nodes.size(); i++) {
        const meshtastic_NodeInfoLite *n = nodes[nodeList.top + i];
        const int y = ROW_Y + i * ROW_STEP;
        const std::string reach = reachText(n);
        const std::string meta = ageText(n) + (reach.empty() ? "" : "  " + reach);
        area(4, y, W - 8, ROW_H, FG, CARD);
        smallFont(d);
        if (portrait()) {
            area(56, y + ROW_H - 15, W - 62, 14, DIM, CARD);
            text(d, 58, y + ROW_H - 15, fit(d, meta, W - 68));
            mainFont(d);
            text(d, 58, y + 3, fit(d, longName(n->num), W - 68));
        } else {
            const int mw = textWidth(d, meta);
            area(W - 14 - mw, y, mw + 10, ROW_H, DIM, CARD);
            text(d, W - 10 - mw, y + (ROW_H - 13) / 2, meta);
            mainFont(d);
            text(d, 58, y + (ROW_H - 19) / 2, fit(d, longName(n->num), W - 76 - mw));
        }
        area(9, y + (ROW_H - 20) / 2, 42, 20, nodeColor(n->num), BLACK);
        mainFont(d);
        centred(d, 30, y + (ROW_H - 19) / 2, fit(d, shortName(n), 40), true);
        addHit(4, y, W - 8, ROW_STEP, Tap::Row, nodeList.top + i);
    }
    tabBar(d);
}

// ---- on-screen keyboard ----------------------------------------------------------------------------------------------

int keyStep()
{
    return portrait() ? 38 : 34;
}

// Light keys with dark letters: one colour area covers the whole keyboard, because BaseUI has too few areas to give
// every key its own background.
void key(OLEDDisplay *d, int x, int y, int w, const std::string &label, Tap tap, int arg = 0)
{
    const int h = keyStep() - 2;
    d->setColor(WHITE);
    d->fillRect(x + 1, y, w - 2, h);
    d->setColor(::BLACK); // the display's draw mode, not this file's colour of the same name
    d->drawString(x + (w - (int)d->getStringWidth(label.c_str())) / 2, y + (h - 19) / 2, label.c_str());
    d->setColor(WHITE);
    addHit(x, y, w, keyStep(), tap, arg); // the touch area has no gaps between keys
}

// ---- emoji picker (approved mockup D:\Hobby\HomeLab911\emoji-picker\mockup.png) -----------------------------------

// Picker contents: the popular ones first, then the rest. Several character codes can share a picture: each picture
// is listed once.
const std::vector<const graphics::Emote *> &emojiList()
{
    static std::vector<const graphics::Emote *> list;
    if (list.empty()) {
        const auto add = [](const graphics::Emote &e) {
            for (const graphics::Emote *have : list)
                if (have->bitmap == e.bitmap)
                    return;
            if (e.width <= 24 && e.height <= 24)
                list.push_back(&e);
        };
        for (const char *wanted : rivPopularEmoji) {
            const std::string plain = wanted, marked = plain + "\uFE0F";
            for (const graphics::Emote &e : emoteSet()) {
                if (plain == e.label || marked == e.label) {
                    add(e);
                    break;
                }
            }
        }
        for (const graphics::Emote &e : emoteSet())
            add(e);
    }
    return list;
}

int emojiColumns()
{
    return portrait() ? 6 : 8;
}

int emojiRows()
{
    return portrait() ? 4 : 3;
}

int emojiPages()
{
    const int per = emojiColumns() * emojiRows();
    return std::max(1, ((int)emojiList().size() + per - 1) / per);
}

// height of whatever sits under the type bar: the icon rows plus one row of buttons, or the letter keys
int panelHeight()
{
    return (emojiOpen ? emojiRows() + 1 : 4) * keyStep();
}

void panelButton(OLEDDisplay *d, int x, int y, int w, const std::string &label, Tap tap)
{
    const int h = keyStep() - 3;
    area(x + 1, y, w - 2, h, FG, KEY);
    mainFont(d);
    centred(d, x + w / 2, y + (h - 19) / 2, label, !portrait());
    addHit(x, y, w, keyStep(), tap);
}

void drawEmojiPicker(OLEDDisplay *d, int top)
{
    const auto &list = emojiList();
    const int cols = emojiColumns(), rows = emojiRows(), cell = W / cols, step = keyStep();
    emojiPage = constrain(emojiPage, 0, emojiPages() - 1);
    for (int r = 0; r < rows; r++) {
        const int y = top + r * step;
        area(1, y + 1, W - 2, step - 2, FG, CARD); // one colour area per row
        for (int c = 0; c < cols; c++) {
            const int index = emojiPage * cols * rows + r * cols + c;
            if (index >= (int)list.size())
                continue;
            const graphics::Emote &e = *list[index];
            d->setColor(WHITE);
            d->drawXbm(c * cell + (cell - e.width) / 2, y + (step - e.height) / 2, e.width, e.height, e.bitmap);
            addHit(c * cell, y, cell, step, Tap::Emoji, index);
        }
    }
    const int y = top + rows * step + 1, u = W / 5;
    panelButton(d, 0, y, u, "abc", Tap::Letters);
    panelButton(d, u, y, u, "< Prev", Tap::EmojiPrev);
    panelButton(d, 2 * u, y, u, "Next >", Tap::EmojiNext);
    panelButton(d, 3 * u, y, u, "space", Tap::Char);
    hits.back().arg = ' ';
    panelButton(d, 4 * u, y, W - 4 * u, "Del", Tap::Erase);
}

// Del removes a whole emoji, including ones made of two character codes
void eraseLast()
{
    for (const graphics::Emote &e : emoteSet()) {
        const size_t len = strlen(e.label);
        if (len && typed.size() >= len && typed.compare(typed.size() - len, len, e.label) == 0) {
            typed.erase(typed.size() - len);
            return;
        }
    }
    chatInput(Key::Erase, 0);
}

void drawKeyboard(OLEDDisplay *d, int top)
{
    static const char *const letters[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const char *const symbols[] = {"1234567890", "-/:;()&@\"", "?!'#*+="};
    const char *const *set = symbolsOn ? symbols : letters;
    area(0, top, W, H - top, KEYLIGHT, BG);
    mainFont(d);
    const int u = W / 10;
    for (int r = 0; r < 3; r++) {
        const int y = top + r * keyStep() + 1;
        const int count = strlen(set[r]);
        const int x0 = (W - count * u) / 2;
        for (int i = 0; i < count; i++) {
            char c = set[r][i];
            if (shiftOn && !symbolsOn)
                c = toupper(c);
            key(d, x0 + i * u, y, u, std::string(1, c), Tap::Char, c);
        }
        if (r == 2) {
            key(d, 0, y, x0, symbolsOn ? "-" : (shiftOn ? "ABC" : "Aa"), symbolsOn ? Tap::Char : Tap::Shift, '-');
            key(d, x0 + count * u, y, W - (x0 + count * u), "Del", Tap::Erase);
        }
    }
    const int y = top + 3 * keyStep() + 1;
    key(d, 0, y, 2 * u, symbolsOn ? "abc" : "123", Tap::Symbols);
    key(d, 2 * u, y, u, ",", Tap::Char, ',');
    key(d, 3 * u, y, 3 * u, "space", Tap::Char, ' ');
    key(d, 6 * u, y, u, "", Tap::EmojiOpen);
    const graphics::Emote *face = graphics::EmoteRenderer::findEmoteByLabel("\U0001F642");
    if (face) {
        d->setColor(::BLACK);
        d->drawXbm(6 * u + (u - face->width) / 2, y + (keyStep() - 2 - face->height) / 2, face->width, face->height,
                   face->bitmap);
        d->setColor(WHITE);
    }
    key(d, 7 * u, y, u, ".", Tap::Char, '.');
    key(d, 8 * u, y, W - 8 * u, "Hide", Tap::Hide);
}

void drawChat(OLEDDisplay *d)
{
    header(d, "< " + chatTitle(openChat), portrait() ? "" : statusText());
    unread.erase(openChat.key());

    std::vector<const StoredMessage *> msgs;
    for (const StoredMessage &m : messageStore.getMessages())
        if (inChat(m, openChat))
            msgs.push_back(&m);
    if (chatScroll > (int)msgs.size() - 1)
        chatScroll = std::max(0, (int)msgs.size() - 1);

    const int kbTop = H - panelHeight();
    const int inputY = keyboardOpen ? kbTop - 33 : H - 38;
    const uint32_t me = nodeDB->getNodeNum();
    if (msgs.empty()) {
        mainFont(d);
        area(0, 40, W, 19, DIM, BG);
        centred(d, W / 2, 40, "No messages yet");
    }
    int bottom = inputY - 3;
    int drawn = 0;
    for (int i = (int)msgs.size() - 1 - chatScroll; i >= 0 && drawn < 6; i--, drawn++) {
        const StoredMessage &m = *msgs[i];
        const bool mine = m.sender == me;
        mainFont(d);
        const int fitLines = std::max(1, (bottom - 30 - 20) / 17);
        const auto lines = wrap(d, MessageStore::getText(m), W - 30, drawn == 0 ? std::min(6, fitLines) : 3);
        const std::string who = mine ? "Me" : shortNameOf(m.sender);
        std::string meta;
        uint16_t metaColor = DIM;
        if (mine) {
            meta = m.ackStatus == AckStatus::ACKED     ? "ack"
                   : m.ackStatus == AckStatus::RELAYED ? "relayed"
                   : m.ackStatus == AckStatus::NACKED  ? "failed"
                   : m.ackStatus == AckStatus::TIMEOUT ? "no ack"
                                                       : "sent";
            if (m.ackStatus == AckStatus::NACKED || m.ackStatus == AckStatus::TIMEOUT)
                metaColor = RED;
        } else if (!m.isBootRelative) {
            meta = clockText(m.timestamp);
        }
        const int h = 20 + 17 * (int)lines.size();
        const int y = bottom - h;
        if (y < 30)
            break;
        const int whoW = textWidth(d, who) + 1;
        int inner = 0;
        for (const auto &l : lines)
            inner = std::max(inner, textWidth(d, l));
        smallFont(d);
        const int metaW = textWidth(d, meta);
        inner = std::max(inner, whoW + metaW + 16);
        const int bw = std::min(W - 10, inner + 16);
        const int x = mine ? W - 5 - bw : 5;
        const uint16_t bg = mine ? MINE : CARD;
        area(x, y, bw, h, FG, bg);
        if (metaW) {
            area(x + bw - metaW - 10, y, metaW + 8, 18, metaColor, bg);
            text(d, x + bw - metaW - 7, y + 4, meta);
        }
        mainFont(d);
        area(x + 5, y, whoW + 8, 18, GREEN, bg);
        text(d, x + 8, y + 1, who, true);
        for (size_t l = 0; l < lines.size(); l++)
            text(d, x + 8, y + 18 + 17 * (int)l, lines[l]);
        bottom = y - 4;
    }

    const int inputW = keyboardOpen ? W - 68 : W - 8;
    const int inputH = keyboardOpen ? 30 : 34;
    area(4, inputY, inputW, inputH, GREEN, BLACK);
    d->setColor(WHITE);
    d->drawRect(4, inputY, inputW, inputH);
    area(6, inputY + 2, inputW - 4, inputH - 4, typed.empty() ? DIM : FG, BLACK);
    mainFont(d);
    if (typed.empty() && !keyboardOpen) {
        text(d, 14, inputY + (inputH - 19) / 2, "Tap here to type ...");
    } else {
        std::string shown = typed;
        while (!shown.empty() && textWidth(d, shown + "_") > inputW - 18) {
            size_t len = graphics::EmoteRenderer::utf8CharLen(static_cast<uint8_t>(shown[0]));
            shown.erase(0, len ? len : 1);
        }
        text(d, 12, inputY + (inputH - 19) / 2, shown + "_");
    }
    addHit(4, inputY, inputW, inputH, Tap::OpenKeyboard);
    if (keyboardOpen) {
        button(d, W - 60, inputY, 56, inputH, "Send", Tap::Send, BLACK, GREEN);
        if (emojiOpen)
            drawEmojiPicker(d, kbTop);
        else
            drawKeyboard(d, kbTop);
    }
}

void drawMap(OLEDDisplay *d)
{
    header(d, "Map", zoomText());
    area(0, 28, W, TABS_Y - 28, MAPLINE, MAPBG);
    MapView view;
    bool ownFix = false;
    smallFont(d);
    if (!mapCentre(view, ownFix)) {
        text(d, 12, 40, "No positions received yet");
    } else {
        view.cx = (W - 44) / 2;
        view.cy = (28 + TABS_Y) / 2;
        view.kmPerPixel = ZOOM_KM[zoomIndex] / 50.0f; // the 50 pixel scale bar is the distance in the header
        d->drawHorizontalLine(view.cx - 8, view.cy, 17);
        d->drawVerticalLine(view.cx, view.cy - 8, 17);
        d->drawHorizontalLine(W - 58, TABS_Y - 8, 51);
        d->drawVerticalLine(W - 58, TABS_Y - 11, 7);
        d->drawVerticalLine(W - 8, TABS_Y - 11, 7);
        plotNodes(d, view, 0, 29, W - 46, TABS_Y - 18, MAPBG);
        if (ownFix) {
            int x, y;
            view.project(view.lat0, view.lon0, x, y);
            if (x >= 3 && x <= W - 70 && y >= 35 && y <= TABS_Y - 20) {
                area(x - 3, y - 7, 26, 13, GREEN, MAPBG);
                d->fillRect(x - 3, y - 3, 7, 7);
                text(d, x + 6, y - 7, "Me", true);
            }
        }
    }
    smallFont(d);
    area(0, TABS_Y - 16, 150, 14, DIM, MAPBG);
    text(d, 8, TABS_Y - 15, "swipe to move");
    button(d, W - 44, 34, 40, 38, "+", Tap::ZoomIn);
    button(d, W - 44, 76, 40, 38, "-", Tap::ZoomOut);
    button(d, W - 44, 118, 40, 38, "Me", Tap::Centre);
    tabBar(d);
}

void drawRadar(OLEDDisplay *d)
{
    header(d, "< Radar", zoomText());
    area(0, 28, W, TABS_Y - 28, MAPLINE, MAPBG);
    MapView view;
    bool ownFix = false;
    smallFont(d);
    if (!mapCentre(view, ownFix) || !ownFix) {
        text(d, 12, 40, "Needs your position");
    } else {
        const int radius = std::min(W - 96, TABS_Y - 36) / 2;
        view.cx = (W - 44) / 2;
        view.cy = (28 + TABS_Y) / 2;
        view.kmPerPixel = ZOOM_KM[zoomIndex] / radius;
        d->drawCircle(view.cx, view.cy, radius);
        d->drawCircle(view.cx, view.cy, radius * 2 / 3);
        d->drawCircle(view.cx, view.cy, radius / 3);
        d->fillRect(view.cx - 2, view.cy - 2, 5, 5);
        const float savedE = panEastKm, savedN = panNorthKm;
        panEastKm = panNorthKm = 0;
        plotNodes(d, view, 0, 29, W - 46, TABS_Y - 4, MAPBG);
        panEastKm = savedE;
        panNorthKm = savedN;
        smallFont(d);
        text(d, 6, 32, "N up");
    }
    button(d, W - 44, 34, 40, 38, "+", Tap::ZoomIn);
    button(d, W - 44, 76, 40, 38, "-", Tap::ZoomOut);
    tabBar(d);
}

// the MQTT monitor takes the place of the RF monitor on a device without a radio
void drawRfMonitor(OLEDDisplay *d)
{
    header(d, "< MQTT monitor", portrait() ? "" : statusText());
    row(d, 0, "Wi-Fi", wifiState(), false);
    row(d, 1, "MQTT", mqttState(), false);
    row(d, 2, "Server", moduleConfig.mqtt.address[0] ? moduleConfig.mqtt.address : "default", false);
    row(d, 3, "Root topic", moduleConfig.mqtt.root[0] ? moduleConfig.mqtt.root : "default", false);
    char heap[32];
    snprintf(heap, sizeof(heap), "%u KB (low %u)", (unsigned)(memGet.getFreeHeap() / 1024),
             (unsigned)(memGet.getMinFreeHeap() / 1024));
    row(d, 4, "Free memory", heap, false);
    tabBar(d);
}

// ---- touch input -----------------------------------------------------------------------------------------------------

void leaveChat()
{
    typed.clear();
    keyboardOpen = false;
    emojiOpen = false;
    page = chatReturn;
}

void tapped(const Hit &hit)
{
    switch (hit.tap) {
    case Tap::Tab:
        keyboardOpen = false;
        emojiOpen = false;
        gotoTab(hit.arg);
        break;
    case Tap::Go:
        page = static_cast<Page>(hit.arg);
        break;
    case Tap::HomeCard:
        graphics::menuHandler::homeBaseMenu();
        break;
    case Tap::Back:
        if (page == Page::Chat)
            leaveChat();
        else
            backPressed();
        break;
    case Tap::Row: {
        int count = 0;
        ListState *list = currentList(count);
        if (!list || hit.arg >= count)
            break;
        list->sel = hit.arg;
        if (page == Page::Nodes)
            selectedNode = sortedNodes()[hit.arg]->num;
        const Page before = page;
        enterPressed();
        if (before != Page::Chat && page == Page::Chat)
            keyboardOpen = emojiOpen = false;
        break;
    }
    case Tap::OpenKeyboard:
        keyboardOpen = true;
        break;
    case Tap::Char:
        if (typed.size() < MAX_TYPED)
            typed += static_cast<char>(hit.arg);
        shiftOn = false;
        break;
    case Tap::Shift:
        shiftOn = !shiftOn;
        break;
    case Tap::Symbols:
        symbolsOn = !symbolsOn;
        break;
    case Tap::Erase:
        eraseLast();
        break;
    case Tap::EmojiOpen:
        emojiOpen = true;
        break;
    case Tap::Letters:
        emojiOpen = false;
        break;
    case Tap::EmojiPrev:
        emojiPage = (emojiPage + emojiPages() - 1) % emojiPages();
        break;
    case Tap::EmojiNext:
        emojiPage = (emojiPage + 1) % emojiPages();
        break;
    case Tap::Emoji:
        if (hit.arg < (int)emojiList().size() && typed.size() + strlen(emojiList()[hit.arg]->label) <= MAX_TYPED)
            typed += emojiList()[hit.arg]->label;
        break;
    case Tap::Send:
        sendTyped();
        break;
    case Tap::Hide:
        keyboardOpen = false;
        emojiOpen = false;
        break;
    case Tap::ZoomIn:
        if (zoomIndex > 0)
            zoomIndex--;
        break;
    case Tap::ZoomOut:
        if (zoomIndex < ZOOMS - 1)
            zoomIndex++;
        break;
    case Tap::Centre:
        panEastKm = panNorthKm = 0;
        break;
    }
}

// direction is where the finger moved
void swiped(input_broker_event direction)
{
    const bool up = direction == INPUT_BROKER_UP, down = direction == INPUT_BROKER_DOWN;
    if (page == Page::Chat) {
        if (down)
            chatScroll++; // pull older messages into view
        else if (up && chatScroll > 0)
            chatScroll--;
        return;
    }
    if (page == Page::Map) {
        const float step = ZOOM_KM[zoomIndex] * 0.8f;
        if (up)
            panNorthKm -= step;
        else if (down)
            panNorthKm += step;
        else if (direction == INPUT_BROKER_LEFT)
            panEastKm += step;
        else
            panEastKm -= step;
        return;
    }
    int count = 0;
    ListState *list = currentList(count);
    if (list && (up || down)) {
        const int jump = std::max(1, ROWS - 1);
        list->top = constrain(list->top + (up ? jump : -jump), 0, std::max(0, count - ROWS));
        list->sel = list->top;
    }
}

bool touchInput(const InputEvent *event)
{
    const bool fromScreen = event->source && strncmp(event->source, "touchscreen", 11) == 0;
    if (!fromScreen) {
        // the BOOT button moves to the next tab
        if (event->inputEvent != INPUT_BROKER_USER_PRESS || page == Page::Chat)
            return false;
        gotoTab((activeTab() + 1) % 5);
        return true;
    }
    switch (event->inputEvent) {
    case INPUT_BROKER_USER_PRESS:
    case INPUT_BROKER_SELECT: // a slow press counts as a tap
        for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
            if (event->touchX >= it->x && event->touchX < it->x + it->w && event->touchY >= it->y &&
                event->touchY < it->y + it->h) {
                const Hit hit = *it;
                tapped(hit);
                hits.clear(); // the next tap waits for the new screen to be drawn
                return true;
            }
        }
        return false;
    case INPUT_BROKER_UP:
    case INPUT_BROKER_DOWN:
    case INPUT_BROKER_LEFT:
    case INPUT_BROKER_RIGHT:
        swiped(event->inputEvent);
        return true;
    default:
        return false;
    }
}
