// RiV custom UI: BaseUI with Meshtastic UI looks and behaviour.
// Layout for 240x135 with a keyboard (Cardputer ADV), following the approved mockup.
//
// Drawing model: the panel buffer is 1 bit per pixel. Colour comes from rectangles ("regions"), each with a colour for
// set pixels and one for clear pixels. So backgrounds are regions, and only text and lines are drawn as set pixels.
// BaseUI has 47 usable regions and its menus need some, so each screen here stays at about 34 or fewer.

// The build tool first rebuilds the ESP-IDF libraries with this folder in its source list but without the project's
// libraries (it happens after another chip was built). The file must be empty in that pass.
#if __has_include(<pb.h>)

#include "configuration.h"

#if defined(RIV_CUSTOM_UI) && HAS_SCREEN

#include "RivUi.h"

#include "GPSStatus.h"
#include "MeshService.h"
#include "MessageStore.h"
#include "NodeDB.h"
#include "PowerStatus.h"
#include "RadioLibInterface.h"
#include "UptimeClock.h"
#include "airtime.h"
#include "gps/GeoCoord.h"
#include "gps/RTC.h"
#include "graphics/EmoteRenderer.h"
#include "graphics/Screen.h"
#include "graphics/ScreenFonts.h"
#include "graphics/TFTColorRegions.h"
#include "graphics/draw/MenuHandler.h"
#include "graphics/draw/NotificationRenderer.h"
#include "main.h"
#include "mesh/Channels.h"
#include "modules/CannedMessageModule.h"
#include "modules/TextMessageModule.h"

#ifdef RIV_TOUCH
#include "memGet.h"
#if !MESHTASTIC_EXCLUDE_MQTT
#include "mqtt/MQTT.h"
#endif
#if HAS_WIFI
#include "mesh/wifi/WiFiAPClient.h"
#include <WiFi.h>
#endif
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace rivui
{
namespace
{

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t BG = rgb(24, 24, 24), CARD = rgb(52, 52, 52), HDR = rgb(36, 36, 36), FG = rgb(236, 236, 236),
                   DIM = rgb(160, 160, 160), GREEN = rgb(103, 234, 148), BLACK = 0, AMBER = rgb(255, 196, 0),
                   BLUE = rgb(90, 170, 255), MINE = rgb(30, 90, 58), MAPBG = rgb(30, 44, 36), MAPLINE = rgb(130, 130, 120),
                   RED = rgb(255, 110, 90);
#ifdef RIV_TOUCH
constexpr uint16_t KEY = rgb(70, 70, 70), KEYLIGHT = rgb(200, 200, 200);
#endif

#ifdef RIV_TOUCH
// set from the real screen size and the page every time the screen is drawn
int W = 320, H = 240;
int ROW_Y = 30, ROW_STEP = 34, ROW_H = 32, ROWS = 5, TABS_Y = 200;
#else
constexpr int W = 240, H = 135;
constexpr int ROW_Y = 18, ROW_STEP = 20, ROW_H = 18, ROWS = 5, TABS_Y = 118;
#endif
int textHeight = 13; // line height of the current font, for emoji placement
constexpr size_t MAX_TYPED = 200;

enum class Page {
    Home,
    Nodes,
    Chats,
    Chat,
    Map,
    Settings,
    SetChannels,
    SetChannel,
    SetDevice,
    SetNetwork,
    SetTools,
    Radar,
    RfMonitor
};

struct ChatId {
    bool direct = false;
    uint8_t channel = 0;
    uint32_t peer = 0;
    uint64_t key() const { return direct ? (0x100000000ULL | peer) : channel; }
};

struct ListState {
    int sel = 0;
    int top = 0;
    void clamp(int count)
    {
        if (sel >= count)
            sel = count - 1;
        if (sel < 0)
            sel = 0;
        if (sel < top)
            top = sel;
        if (sel >= top + ROWS)
            top = sel - ROWS + 1;
        if (top > std::max(0, count - ROWS))
            top = std::max(0, count - ROWS);
    }
    // lists stop at both ends, they do not wrap around
    void move(int step, int count)
    {
        sel += step;
        clamp(count);
    }
};

Page page = Page::Home;
Page chatReturn = Page::Chats;
ListState nodeList, chatList, setList, chanList, chanItemList, devList, netList, toolList;
uint32_t selectedNode = 0; // the highlight follows the node when the list re-sorts
uint8_t editChannel = 0;
ChatId openChat;
std::string typed;
int chatScroll = 0; // messages scrolled back from the newest
std::map<uint64_t, uint16_t> unread;

int zoomIndex = 4;
float panEastKm = 0, panNorthKm = 0;
const float ZOOM_KM[] = {0.5f, 1, 2, 5, 10, 25, 50, 100, 250, 500};
constexpr int ZOOMS = sizeof(ZOOM_KM) / sizeof(ZOOM_KM[0]);

// ---- incoming messages, for the unread counters ---------------------------------------------------------------------

class MessageWatch
{
  public:
    int onText(const meshtastic_MeshPacket *p)
    {
        if (!p || p->from == 0 || p->from == nodeDB->getNodeNum())
            return 0;
        ChatId id;
        if (isBroadcast(p->to)) {
            id.channel = p->channel;
        } else {
            id.direct = true;
            id.peer = p->from;
        }
        if (!(page == Page::Chat && openChat.key() == id.key())) {
            if (unread[id.key()] < 99)
                unread[id.key()]++;
        } else {
            chatScroll = 0;
        }
        if (screen)
            screen->runNow();
        return 0;
    }
    CallbackObserver<MessageWatch, const meshtastic_MeshPacket *> observer{this, &MessageWatch::onText};
};

void watchMessages()
{
    static MessageWatch *watch = nullptr;
    if (!watch && textMessageModule) {
        watch = new MessageWatch();
        watch->observer.observe(textMessageModule);
    }
}

int totalUnread()
{
    int n = 0;
    for (const auto &u : unread)
        n += u.second;
    return n;
}

// ---- drawing helpers ------------------------------------------------------------------------------------------------

void area(int x, int y, int w, int h, uint16_t fg, uint16_t bg)
{
    graphics::registerTFTColorRegionDirect(x, y, w, h, fg, bg);
}

void smallFont(OLEDDisplay *d)
{
    d->setFont(FONT_SMALL_LOCAL);
    d->setTextAlignment(TEXT_ALIGN_LEFT);
    d->setColor(WHITE);
    textHeight = 13;
}

void bigFont(OLEDDisplay *d)
{
    d->setFont(FONT_MEDIUM_LOCAL);
    d->setTextAlignment(TEXT_ALIGN_LEFT);
    d->setColor(WHITE);
}

#include "RivEmojiData.inc"

// the popular icons added here, followed by BaseUI's own set
const std::vector<graphics::Emote> &emoteSet()
{
    static std::vector<graphics::Emote> set;
    if (set.empty()) {
        set.insert(set.end(), std::begin(rivExtraEmotes), std::end(rivExtraEmotes));
        set.insert(set.end(), graphics::emotes, graphics::emotes + graphics::numEmotes);
    }
    return set;
}

int textWidth(OLEDDisplay *d, const std::string &s)
{
    return graphics::EmoteRenderer::measureStringWithEmotes(d, s.c_str(), emoteSet().data(), emoteSet().size());
}

std::string fit(OLEDDisplay *d, const std::string &s, int maxWidth)
{
    return graphics::EmoteRenderer::truncateToWidth(d, s, maxWidth, std::string("..."), emoteSet().data(), emoteSet().size());
}

// draws text in the current font; returns its width
int text(OLEDDisplay *d, int x, int y, const std::string &s, bool bold = false)
{
    graphics::EmoteRenderer::drawStringWithEmotes(d, x, y, s.c_str(), textHeight, emoteSet().data(), emoteSet().size(), 1,
                                                  false);
    if (bold)
        graphics::EmoteRenderer::drawStringWithEmotes(d, x + 1, y, s.c_str(), textHeight, emoteSet().data(), emoteSet().size(),
                                                      1, false);
    return textWidth(d, s) + (bold ? 1 : 0);
}

std::string clockText(uint32_t localSecs)
{
    char buf[8];
    snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)((localSecs % 86400) / 3600), (unsigned)((localSecs % 3600) / 60));
    return buf;
}

std::string statusText()
{
    std::string s;
    const uint32_t now = getValidTime(RTCQualityDevice, true);
    if (now > 0)
        s = clockText(now);
    if (powerStatus && powerStatus->getHasBattery()) {
        char b[8];
        snprintf(b, sizeof(b), "%u%%", (unsigned)std::min<int>(100, powerStatus->getBatteryChargePercent()));
        if (!s.empty())
            s += "  ";
        s += b;
    }
    return s;
}

#ifndef RIV_TOUCH
void header(OLEDDisplay *d, const std::string &title, const std::string &status)
{
    smallFont(d);
    area(0, 0, W, 16, DIM, HDR);
    const int sw = textWidth(d, status);
    const std::string t = fit(d, title, W - sw - 16);
    area(0, 0, textWidth(d, t) + 8, 16, GREEN, HDR);
    text(d, 4, 1, t, true);
    text(d, W - 4 - sw, 1, status);
}

#endif

int activeTab()
{
    switch (page) {
    case Page::Home:
        return 0;
    case Page::Nodes:
        return 1;
    case Page::Chats:
    case Page::Chat:
        return 2;
    case Page::Map:
        return 3;
    default:
        return 4;
    }
}

#ifndef RIV_TOUCH
void tabBar(OLEDDisplay *d)
{
    // keys 3-7 are the ones physically below these tabs on the Cardputer ADV
    static const char *const names[] = {"3 Home", "4 Nodes", "5 Chats", "6 Map", "7 Set"};
    smallFont(d);
    area(0, TABS_Y, W, H - TABS_Y, DIM, HDR);
    const int active = activeTab();
    area(active * 48 + 1, TABS_Y + 1, 46, H - TABS_Y - 2, BLACK, GREEN);
    for (int i = 0; i < 5; i++) {
        const int tw = textWidth(d, names[i]);
        text(d, i * 48 + (48 - tw) / 2, TABS_Y + 2, names[i]);
    }
}

// one list row: text on the left, a quieter value on the right
void row(OLEDDisplay *d, int slot, const std::string &left, const std::string &right, bool selected, uint16_t leftColor = FG,
         int leftX = 8)
{
    const int y = ROW_Y + slot * ROW_STEP;
    smallFont(d);
    const int rw = right.empty() ? 0 : textWidth(d, right);
    if (selected) {
        area(3, y, W - 6, ROW_H, BLACK, GREEN);
    } else {
        area(3, y, W - 6, ROW_H, leftColor, CARD);
        if (rw)
            area(W - 10 - rw, y, rw + 7, ROW_H, DIM, CARD);
    }
    text(d, leftX, y + 2, fit(d, left, W - leftX - 14 - rw), selected);
    if (rw)
        text(d, W - 8 - rw, y + 2, right);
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
        row(d, i, it.left, it.right, state.top + i == state.sel, it.color);
    }
}

#else
#include "RivUiTouchWidgets.inc"
#endif

// ---- node data -------------------------------------------------------------------------------------------------------

std::string shortName(const meshtastic_NodeInfoLite *n)
{
    if (nodeInfoLiteHasUser(n) && n->short_name[0])
        return n->short_name;
    char b[8];
    snprintf(b, sizeof(b), "%04x", (unsigned)(n->num & 0xffff));
    return b;
}

std::string longName(uint32_t num)
{
    const meshtastic_NodeInfoLite *n = nodeDB->getMeshNode(num);
    if (nodeInfoLiteHasUser(n) && n->long_name[0])
        return n->long_name;
    char b[12];
    snprintf(b, sizeof(b), "!%08x", (unsigned)num);
    return b;
}

std::string shortNameOf(uint32_t num)
{
    const meshtastic_NodeInfoLite *n = nodeDB->getMeshNode(num);
    if (n)
        return shortName(n);
    char b[8];
    snprintf(b, sizeof(b), "%04x", (unsigned)(num & 0xffff));
    return b;
}

uint16_t nodeColor(uint32_t num)
{
    static const uint16_t colors[] = {GREEN, BLUE, AMBER, FG};
    return colors[(num ^ (num >> 8)) % 4];
}

std::vector<const meshtastic_NodeInfoLite *> sortedNodes()
{
    std::vector<const meshtastic_NodeInfoLite *> list;
    const size_t count = nodeDB->getNumMeshNodes();
    list.reserve(count);
    for (size_t i = 0; i < count; i++) {
        const meshtastic_NodeInfoLite *n = nodeDB->getMeshNodeByIndex(i);
        if (n && n->num != nodeDB->getNodeNum() && !nodeInfoLiteIsIgnored(n))
            list.push_back(n);
    }
    std::stable_sort(list.begin(), list.end(), [](const meshtastic_NodeInfoLite *a, const meshtastic_NodeInfoLite *b) {
        return a->last_heard > b->last_heard;
    });
    return list;
}

bool positionOf(uint32_t num, double &lat, double &lon)
{
    meshtastic_PositionLite p;
    if (!nodeDB->copyNodePosition(num, p) || (p.latitude_i == 0 && p.longitude_i == 0))
        return false;
    lat = p.latitude_i * 1e-7;
    lon = p.longitude_i * 1e-7;
    return true;
}

std::string ageText(const meshtastic_NodeInfoLite *n)
{
    const uint32_t s = sinceLastSeen(n);
    if (s == SINCE_UNKNOWN || n->last_heard == 0)
        return "?";
    char b[8];
    if (s < 60)
        snprintf(b, sizeof(b), "%us", (unsigned)s);
    else if (s < 3600)
        snprintf(b, sizeof(b), "%um", (unsigned)(s / 60));
    else if (s < 86400)
        snprintf(b, sizeof(b), "%uh", (unsigned)(s / 3600));
    else
        snprintf(b, sizeof(b), "%ud", (unsigned)(s / 86400));
    return b;
}

// distance when both positions are known, otherwise how the node was reached
std::string reachText(const meshtastic_NodeInfoLite *n)
{
    double myLat, myLon, lat, lon;
    char b[16] = "";
    if (positionOf(nodeDB->getNodeNum(), myLat, myLon) && positionOf(n->num, lat, lon)) {
        const float m = GeoCoord::latLongToMeter(myLat, myLon, lat, lon);
        if (m < 1000)
            snprintf(b, sizeof(b), "%dm", (int)m);
        else if (m < 10000)
            snprintf(b, sizeof(b), "%.1fkm", m / 1000);
        else
            snprintf(b, sizeof(b), "%dkm", (int)(m / 1000 + 0.5f));
    } else if (nodeInfoLiteViaMqtt(n)) {
        snprintf(b, sizeof(b), "MQTT");
    } else if (n->has_hops_away) {
        snprintf(b, sizeof(b), "%u hop", (unsigned)n->hops_away);
    }
    return b;
}

// ---- chat data -------------------------------------------------------------------------------------------------------

bool channelUsed(uint8_t i)
{
    return i < channels.getNumChannels() && channels.getByIndex(i).role != meshtastic_Channel_Role_DISABLED;
}

std::string channelName(uint8_t i)
{
    const char *n = channels.getName(i);
    if (n && n[0])
        return n;
    char b[8];
    snprintf(b, sizeof(b), "Ch%u", (unsigned)i);
    return b;
}

bool inChat(const StoredMessage &m, const ChatId &id)
{
    if (!id.direct)
        return m.type == MessageType::BROADCAST && m.channelIndex == id.channel;
    if (m.type != MessageType::DM_TO_US)
        return false;
    const uint32_t me = nodeDB->getNodeNum();
    return (m.sender == id.peer && m.dest == me) || (m.sender == me && m.dest == id.peer);
}

std::string chatTitle(const ChatId &id)
{
    return id.direct ? "@ " + longName(id.peer) : "# " + channelName(id.channel);
}

// channels first, then direct chats with the newest first
std::vector<ChatId> chatIds()
{
    std::vector<ChatId> ids;
    for (uint8_t i = 0; i < channels.getNumChannels(); i++) {
        if (channelUsed(i)) {
            ChatId c;
            c.channel = i;
            ids.push_back(c);
        }
    }
    auto addPeer = [&ids](uint32_t peer) {
        for (const ChatId &c : ids)
            if (c.direct && c.peer == peer)
                return;
        ChatId c;
        c.direct = true;
        c.peer = peer;
        ids.push_back(c);
    };
    const auto &messages = messageStore.getMessages();
    for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
        if (it->type == MessageType::DM_TO_US) {
            const uint32_t peer = it->sender == nodeDB->getNodeNum() ? it->dest : it->sender;
            addPeer(peer);
        }
    }
    for (const auto &u : unread)
        if (u.first > 0xffffffffULL && u.second)
            addPeer(static_cast<uint32_t>(u.first));
    return ids;
}

void openChatWith(const ChatId &id, Page from)
{
    openChat = id;
    chatReturn = from;
    typed.clear();
    chatScroll = 0;
    unread.erase(id.key());
    page = Page::Chat;
}

// splits text into lines no wider than maxWidth, at spaces where possible, never inside a UTF-8 character
std::vector<std::string> wrap(OLEDDisplay *d, const std::string &s, int maxWidth, size_t maxLines)
{
    std::vector<std::string> lines;
    std::string line;
    size_t lastSpace = std::string::npos;
    for (size_t i = 0; i < s.size() && lines.size() < maxLines;) {
        size_t len = graphics::EmoteRenderer::utf8CharLen(static_cast<uint8_t>(s[i]));
        if (len == 0 || i + len > s.size())
            len = 1;
        const std::string ch = s.substr(i, len);
        i += len;
        if (ch == "\n") {
            lines.push_back(line);
            line.clear();
            lastSpace = std::string::npos;
            continue;
        }
        if (ch == "\r" || ch == "\x07")
            continue;
        if (!line.empty() && textWidth(d, line + ch) > maxWidth) {
            if (lastSpace != std::string::npos && ch != " ") {
                lines.push_back(line.substr(0, lastSpace));
                line = line.substr(lastSpace + 1);
            } else {
                lines.push_back(line);
                line.clear();
            }
            lastSpace = std::string::npos;
            if (ch == " " && line.empty())
                continue;
        }
        if (ch == " ")
            lastSpace = line.size();
        line += ch;
    }
    if (!line.empty() && lines.size() < maxLines)
        lines.push_back(line);
    if (lines.empty())
        lines.push_back("");
    return lines;
}

#ifndef RIV_TOUCH
// ---- screens ---------------------------------------------------------------------------------------------------------

void drawHome(OLEDDisplay *d)
{
    header(d, "Meshtastic", statusText());

    area(3, 19, W - 6, 33, FG, CARD);
    bigFont(d);
    const std::string name = owner.long_name[0] ? owner.long_name : "Meshtastic";
    d->drawString(8, 19, fit(d, name, W - 20).c_str());
    smallFont(d);
    char id[48];
    snprintf(id, sizeof(id), "!%08x  -  %s", (unsigned)nodeDB->getNodeNum(), channelName(channels.getPrimaryIndex()).c_str());
    area(3, 38, W - 6, 14, DIM, CARD);
    text(d, 8, 38, fit(d, id, W - 16));

    char value[32];
    snprintf(value, sizeof(value), "%u of %u", (unsigned)nodeDB->getNumOnlineMeshNodes(), (unsigned)nodeDB->getNumMeshNodes());
    auto line = [d](int y, const std::string &left, const std::string &right, uint16_t color) {
        smallFont(d);
        const int rw = textWidth(d, right);
        area(3, y, W - 6, ROW_H, color, CARD);
        area(W - 10 - rw, y, rw + 7, ROW_H, DIM, CARD);
        text(d, 8, y + 2, fit(d, left, W - 22 - rw));
        text(d, W - 8 - rw, y + 2, right);
    };
    line(54, "Nodes online", value, GREEN);

    const int fresh = totalUnread();
    snprintf(value, sizeof(value), "%d unread", fresh);
    line(74, "Messages", value, AMBER);

    char radio[48];
    snprintf(radio, sizeof(radio), "Ch util %d%%  -  TX %.1f%%",
             airTime ? (int)(airTime->channelUtilizationPercent() + 0.5f) : 0, airTime ? airTime->utilizationTXPercent() : 0.0f);
    std::string gpsText = "GPS off";
    if (config.position.gps_mode == meshtastic_Config_PositionConfig_GpsMode_ENABLED && gpsStatus) {
        if (gpsStatus->getHasLock()) {
            snprintf(value, sizeof(value), "GPS %u sat", (unsigned)gpsStatus->getNumSatellites());
            gpsText = value;
        } else {
            gpsText = "GPS no fix";
        }
    }
    line(94, radio, gpsText, FG);
    tabBar(d);
}

void drawNodes(OLEDDisplay *d)
{
    const auto nodes = sortedNodes();
    char count[24];
    snprintf(count, sizeof(count), "%u/%u", (unsigned)nodeDB->getNumOnlineMeshNodes(), (unsigned)nodeDB->getNumMeshNodes());
    header(d, "Nodes", count);

    for (size_t i = 0; i < nodes.size(); i++)
        if (nodes[i]->num == selectedNode)
            nodeList.sel = i;
    nodeList.clamp(nodes.size());
    selectedNode = nodes.empty() ? 0 : nodes[nodeList.sel]->num;

    if (nodes.empty())
        row(d, 0, "No other nodes yet", "", false, DIM);
    for (int i = 0; i < ROWS && nodeList.top + i < (int)nodes.size(); i++) {
        const meshtastic_NodeInfoLite *n = nodes[nodeList.top + i];
        const bool sel = nodeList.top + i == nodeList.sel;
        std::string meta = ageText(n);
        const std::string reach = reachText(n);
        if (!reach.empty())
            meta += "  " + reach;
        row(d, i, longName(n->num), meta, sel, FG, 42);
        const int y = ROW_Y + i * ROW_STEP;
        area(6, y + 2, 31, 14, nodeColor(n->num), BLACK);
        smallFont(d);
        const std::string badge = fit(d, shortName(n), 29);
        text(d, 21 - textWidth(d, badge) / 2, y + 2, badge, true);
    }
    tabBar(d);
}

#endif

void drawChats(OLEDDisplay *d)
{
    header(d, "Chats", statusText());
    const auto ids = chatIds();
    std::vector<Item> items;
    for (const ChatId &c : ids) {
        std::string right;
        const auto u = unread.find(c.key());
        if (u != unread.end() && u->second) {
            right = std::to_string(u->second) + " new";
        } else {
            const auto &messages = messageStore.getMessages();
            for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
                if (inChat(*it, c)) {
                    if (!it->isBootRelative)
                        right = clockText(it->timestamp);
                    break;
                }
            }
        }
        items.push_back({chatTitle(c), right, FG});
    }
    items.push_back({"Channels...", ">", DIM});
    itemList(d, items, chatList);
    tabBar(d);
}

#ifndef RIV_TOUCH
void drawChat(OLEDDisplay *d)
{
    header(d, "< " + chatTitle(openChat), statusText());
    unread.erase(openChat.key());

    std::vector<const StoredMessage *> msgs;
    for (const StoredMessage &m : messageStore.getMessages())
        if (inChat(m, openChat))
            msgs.push_back(&m);
    if (chatScroll > (int)msgs.size() - 1)
        chatScroll = std::max(0, (int)msgs.size() - 1);

    const uint32_t me = nodeDB->getNodeNum();
    smallFont(d);
    if (msgs.empty()) {
        area(0, 50, W, 16, DIM, BG);
        text(d, 76, 50, "No messages yet");
    }
    // newest at the bottom, older ones above it while they fit
    int bottom = 113;
    int drawn = 0;
    for (int i = (int)msgs.size() - 1 - chatScroll; i >= 0 && drawn < 6; i--, drawn++) {
        const StoredMessage &m = *msgs[i];
        const bool mine = m.sender == me;
        const size_t maxLines = drawn == 0 ? 6 : 3;
        const auto lines = wrap(d, MessageStore::getText(m), W - 24, maxLines);
        const std::string who = mine ? "Me" : shortNameOf(m.sender);
        std::string meta;
        uint16_t metaColor = DIM;
        if (mine) {
            switch (m.ackStatus) {
            case AckStatus::ACKED:
                meta = "ack";
                break;
            case AckStatus::RELAYED:
                meta = "relayed";
                break;
            case AckStatus::NACKED:
                meta = "failed";
                metaColor = RED;
                break;
            case AckStatus::TIMEOUT:
                meta = "no ack";
                metaColor = RED;
                break;
            default:
                meta = "sent";
                break;
            }
        } else if (!m.isBootRelative) {
            meta = clockText(m.timestamp);
        }
        const int h = 15 + 12 * (int)lines.size();
        const int y = bottom - h;
        if (y < 18)
            break;
        const int whoW = textWidth(d, who) + 1, metaW = textWidth(d, meta);
        int inner = whoW + metaW + 14;
        for (const auto &l : lines)
            inner = std::max(inner, textWidth(d, l));
        const int bw = std::min(W - 8, inner + 12);
        const int x = mine ? W - 4 - bw : 4;
        const uint16_t bg = mine ? MINE : CARD;
        area(x, y, bw, h, FG, bg);
        area(x + 3, y, whoW + 6, 14, GREEN, bg);
        text(d, x + 6, y + 1, who, true);
        if (metaW) {
            area(x + bw - metaW - 8, y, metaW + 6, 14, metaColor, bg);
            text(d, x + bw - metaW - 5, y + 1, meta);
        }
        for (size_t l = 0; l < lines.size(); l++)
            text(d, x + 6, y + 13 + 12 * (int)l, lines[l]);
        bottom = y - 3;
    }

    // input box; the tab bar is hidden here so that digits can be typed
    area(3, 116, W - 6, 18, GREEN, BLACK);
    d->drawRect(3, 116, W - 6, 18);
    smallFont(d);
    if (typed.empty()) {
        area(5, 118, W - 10, 14, DIM, BLACK);
        text(d, 8, 118, "Type here ...");
        const std::string hint = "Enter: send";
        text(d, W - 8 - textWidth(d, hint), 118, hint);
    } else {
        area(5, 118, W - 10, 14, FG, BLACK);
        // show the end of what is being typed
        std::string shown = typed;
        while (!shown.empty() && textWidth(d, shown + "_") > W - 18) {
            size_t len = graphics::EmoteRenderer::utf8CharLen(static_cast<uint8_t>(shown[0]));
            shown.erase(0, len ? len : 1);
        }
        text(d, 8, 118, shown + "_");
    }
}

#endif

// positions relative to the map centre, north up
struct MapView {
    double lat0 = 0, lon0 = 0;
    float kmPerPixel = 1;
    int cx = 0, cy = 0;
    void project(double lat, double lon, int &x, int &y) const
    {
        const double east = (lon - lon0) * 111.32 * cos(lat0 * DEG_TO_RAD);
        const double north = (lat - lat0) * 110.57;
        x = cx + (int)lround(constrain((east - panEastKm) / kmPerPixel, -2000.0, 2000.0));
        y = cy - (int)lround(constrain((north - panNorthKm) / kmPerPixel, -2000.0, 2000.0));
    }
};

// draws nodes inside the rectangle; returns how many
int plotNodes(OLEDDisplay *d, const MapView &view, int left, int top, int right, int bottom, uint16_t bg)
{
    int shown = 0;
    smallFont(d);
    for (const meshtastic_NodeInfoLite *n : sortedNodes()) {
        double lat, lon;
        if (shown >= 14 || !positionOf(n->num, lat, lon))
            continue;
        int x, y;
        view.project(lat, lon, x, y);
        if (x < left + 3 || x > right - 4 || y < top + 4 || y > bottom - 4)
            continue;
        const std::string name = shortName(n);
        const int tw = textWidth(d, name);
        const bool leftSide = x + 6 + tw > right;
        const int tx = leftSide ? x - 6 - tw : x + 6;
        const int ry = constrain(y - 7, top, bottom - 13);
        area(leftSide ? tx - 1 : x - 3, ry, tw + 11, 13, nodeColor(n->num), bg);
        d->fillRect(x - 3, y - 3, 7, 7);
        text(d, tx, ry, name, true);
        shown++;
    }
    return shown;
}

// the map is centred on this node; without a fix it uses the most recently heard node that has a position
bool mapCentre(MapView &view, bool &ownFix)
{
    ownFix = positionOf(nodeDB->getNodeNum(), view.lat0, view.lon0);
    if (ownFix)
        return true;
    for (const meshtastic_NodeInfoLite *n : sortedNodes())
        if (positionOf(n->num, view.lat0, view.lon0))
            return true;
    return false;
}

std::string zoomText()
{
    char b[16];
    snprintf(b, sizeof(b), "%g km", (double)ZOOM_KM[zoomIndex]);
    return b;
}

#ifndef RIV_TOUCH
void drawMap(OLEDDisplay *d)
{
    header(d, "Map", zoomText());
    area(0, 16, W, TABS_Y - 16, MAPLINE, MAPBG);
    MapView view;
    bool ownFix = false;
    smallFont(d);
    if (!mapCentre(view, ownFix)) {
        text(d, 54, 58, "No positions received yet");
    } else {
        view.cx = W / 2;
        view.cy = 66;
        view.kmPerPixel = ZOOM_KM[zoomIndex] / 50.0f; // the distance in the header is 50 pixels: centre to top edge
        // cross at the centre of the view and a scale bar; there is no road data on this device
        d->drawHorizontalLine(view.cx - 4, view.cy, 9);
        d->drawVerticalLine(view.cx, view.cy - 4, 9);
        d->drawHorizontalLine(W - 56, 108, 51);
        d->drawVerticalLine(W - 56, 105, 7);
        d->drawVerticalLine(W - 6, 105, 7);
        plotNodes(d, view, 0, 17, W - 1, 103, MAPBG);
        if (ownFix) {
            int x, y;
            view.project(view.lat0, view.lon0, x, y);
            if (x >= 3 && x <= W - 24 && y >= 21 && y <= 99) {
                area(x - 3, y - 7, 26, 13, GREEN, MAPBG);
                d->fillRect(x - 3, y - 3, 7, 7);
                smallFont(d);
                text(d, x + 6, y - 7, "Me", true);
            }
        }
    }
    smallFont(d);
    area(0, 104, 150, 13, DIM, MAPBG);
    text(d, 4, 103, ownFix || !positionOf(nodeDB->getNodeNum(), view.lat0, view.lon0) ? "+/- zoom   arrows pan" : "");
    tabBar(d);
}

void drawRadar(OLEDDisplay *d)
{
    header(d, "< Radar", zoomText());
    area(0, 16, W, TABS_Y - 16, MAPLINE, MAPBG);
    MapView view;
    bool ownFix = false;
    smallFont(d);
    if (!mapCentre(view, ownFix) || !ownFix) {
        text(d, 62, 58, "Needs your position");
    } else {
        view.cx = W / 2;
        view.cy = 67;
        view.kmPerPixel = ZOOM_KM[zoomIndex] / 49.0f;
        d->drawCircle(view.cx, view.cy, 49);
        d->drawCircle(view.cx, view.cy, 33);
        d->drawCircle(view.cx, view.cy, 16);
        d->fillRect(view.cx - 2, view.cy - 2, 5, 5);
        const float savedE = panEastKm, savedN = panNorthKm;
        panEastKm = panNorthKm = 0;
        plotNodes(d, view, 0, 17, W - 1, 117, MAPBG);
        panEastKm = savedE;
        panNorthKm = savedN;
        smallFont(d);
        text(d, 4, 20, "N up");
        text(d, 4, 103, "+/- range");
    }
    tabBar(d);
}

void drawRfMonitor(OLEDDisplay *d)
{
    header(d, "< RF monitor", statusText());
    char value[32];
    auto stat = [d](int slot, const char *name, const char *v) { row(d, slot, name, v, false); };
    snprintf(value, sizeof(value), "%.1f%%", airTime ? airTime->channelUtilizationPercent() : 0.0f);
    stat(0, "Channel use", value);
    snprintf(value, sizeof(value), "%.2f%%", airTime ? airTime->utilizationTXPercent() : 0.0f);
    stat(1, "My airtime (1 hour)", value);
    RadioLibInterface *radio = RadioLibInterface::instance;
    snprintf(value, sizeof(value), "%u / %u bad", radio ? (unsigned)radio->rxGood : 0u, radio ? (unsigned)radio->rxBad : 0u);
    stat(2, "Received", value);
    snprintf(value, sizeof(value), "%u / %u relayed", radio ? (unsigned)radio->txGood : 0u,
             radio ? (unsigned)radio->txRelay : 0u);
    stat(3, "Sent", value);
    std::string last = "-";
    for (const meshtastic_NodeInfoLite *n : sortedNodes()) {
        if (!nodeInfoLiteViaMqtt(n) && nodeInfoLiteHasSnr(n)) {
            snprintf(value, sizeof(value), "%s  %.1f dB", shortName(n).c_str(), n->snr);
            last = value;
            break;
        }
    }
    row(d, 4, "Last heard by radio", last, false);
    tabBar(d);
}

#endif

const char *onOff(bool on)
{
    return on ? "On" : "Off";
}

std::vector<Item> settingsItems()
{
    const std::string region = myRegion && myRegion->name ? myRegion->name : "UNSET";
#ifdef RIV_TOUCH
    return {{W < 300 ? "Region" : "Region / preset", region + "  >", FG},
            {"Channels", ">", FG},
            {"Device & Display", ">", FG},
            {W < 300 ? "BT / Wi-Fi / MQTT" : "Bluetooth / Wi-Fi / MQTT", ">", FG},
            {W < 300 ? "Tools" : "Tools: radar, MQTT monitor", ">", FG}};
#else
    return {{"LoRa", region + "  >", FG},
            {"Channels", ">", FG},
            {"Device & Display", ">", FG},
            {"Bluetooth / Wi-Fi / MQTT", ">", FG},
            {"Tools: radar, RF monitor", ">", FG}};
#endif
}

std::vector<uint8_t> usedChannels()
{
    std::vector<uint8_t> used;
    for (uint8_t i = 0; i < channels.getNumChannels(); i++)
        if (channelUsed(i))
            used.push_back(i);
    return used;
}

std::vector<Item> channelItems()
{
    std::vector<Item> items;
    for (uint8_t i : usedChannels()) {
        const auto &s = channels.getByIndex(i).settings;
        std::string right = std::string("up ") + onOff(s.uplink_enabled) + "  down " + onOff(s.downlink_enabled) + "  >";
#ifdef RIV_TOUCH
        if (W < 300)
            right = std::string("U ") + onOff(s.uplink_enabled) + " D " + onOff(s.downlink_enabled);
#endif
        items.push_back({"# " + channelName(i), right, FG});
    }
    return items;
}

std::vector<Item> channelEditItems()
{
    const auto &s = channels.getByIndex(editChannel).settings;
    return {{"Open chat", ">", FG},
            {"MQTT uplink", onOff(s.uplink_enabled), FG},
#ifdef RIV_MQTT_ONLY
            {"MQTT downlink", onOff(s.downlink_enabled), FG}};
#else
            {"MQTT downlink (to LoRa)", onOff(s.downlink_enabled), FG}};
#endif
}

std::vector<Item> deviceItems()
{
    return {{"Display options", ">", FG},
            {"Notification sounds", ">", FG},
#if !MESHTASTIC_EXCLUDE_GPS
            {"GPS", ">", FG},
#endif
            {"Position / node info menu", ">", FG},
            {"Reboot / Shutdown", ">", FG}};
}

std::vector<Item> networkItems()
{
    return {{"Bluetooth", std::string(onOff(config.bluetooth.enabled)) + "  >", FG},
            {"Wi-Fi", std::string(onOff(config.network.wifi_enabled)) + "  >", FG},
            {"MQTT", std::string(onOff(moduleConfig.mqtt.enabled)) + "  >", FG}};
}

std::vector<Item> toolItems()
{
#ifdef RIV_TOUCH
    return {{"Radar", ">", FG}, {"MQTT monitor", ">", FG}};
#else
    return {{"Radar", ">", FG}, {"RF monitor", ">", FG}};
#endif
}

void drawListPage(OLEDDisplay *d, const std::string &title, const std::vector<Item> &items, ListState &state)
{
    header(d, title, statusText());
    itemList(d, items, state);
    tabBar(d);
}

// ---- actions ---------------------------------------------------------------------------------------------------------

// BaseUI's own send routine: it handles encryption for direct messages, history and delivery status
struct SendAccess : public CannedMessageModule {
    using CannedMessageModule::sendText;
};

void sendTyped()
{
    if (typed.empty() || !cannedMessageModule)
        return;
    const uint32_t dest = openChat.direct ? openChat.peer : NODENUM_BROADCAST;
    uint8_t channel = openChat.channel;
    if (openChat.direct) {
        const meshtastic_NodeInfoLite *n = nodeDB->getMeshNode(openChat.peer);
        channel = n ? n->channel : channels.getPrimaryIndex();
    }
    (cannedMessageModule->*(&SendAccess::sendText))(dest, channel, typed.c_str(), false);
    graphics::NotificationRenderer::resetBanner(); // no "Sending..." popup: the bubble shows the status
    typed.clear();
    chatScroll = 0;
}

void toggleChannelFlag(bool downlink)
{
    meshtastic_Channel c = channels.getByIndex(editChannel);
    if (downlink)
        c.settings.downlink_enabled = !c.settings.downlink_enabled;
    else
        c.settings.uplink_enabled = !c.settings.uplink_enabled;
    channels.setChannel(c);
    channels.onConfigChanged();
    service->reloadConfig(SEGMENT_CHANNELS);
}

void gotoTab(int tab)
{
    static const Page pages[] = {Page::Home, Page::Nodes, Page::Chats, Page::Map, Page::Settings};
    page = pages[constrain(tab, 0, 4)];
}

// ---- input -----------------------------------------------------------------------------------------------------------

enum class Key { None, Up, Down, Left, Right, Enter, Back, Erase, Char };

bool chatInput(Key key, char c)
{
    switch (key) {
    case Key::Back:
        typed.clear();
        page = chatReturn;
        return true;
    case Key::Enter:
        sendTyped();
        return true;
    case Key::Erase:
        // remove one whole UTF-8 character
        while (!typed.empty()) {
            const uint8_t last = static_cast<uint8_t>(typed.back());
            typed.pop_back();
            if ((last & 0xC0) != 0x80)
                break;
        }
        return true;
    case Key::Up:
        chatScroll++;
        return true;
    case Key::Down:
        if (chatScroll > 0)
            chatScroll--;
        return true;
    case Key::Char:
        if (c == '`') { // the key labelled esc, while typing
            typed.clear();
            page = chatReturn;
        } else if (typed.size() < MAX_TYPED) {
            typed += c;
        }
        return true;
    default:
        return false;
    }
}

bool mapInput(Key key, char c)
{
    const float step = ZOOM_KM[zoomIndex] * 0.4f;
    if (key == Key::Char && (c == '=' || c == '+')) {
        if (zoomIndex > 0)
            zoomIndex--;
    } else if (key == Key::Char && (c == '-' || c == '_')) {
        if (zoomIndex < ZOOMS - 1)
            zoomIndex++;
    } else if (page == Page::Map && key == Key::Up) {
        panNorthKm += step;
    } else if (page == Page::Map && key == Key::Down) {
        panNorthKm -= step;
    } else if (page == Page::Map && key == Key::Left) {
        panEastKm -= step;
    } else if (page == Page::Map && key == Key::Right) {
        panEastKm += step;
    } else if (page == Page::Map && key == Key::Enter) {
        panEastKm = panNorthKm = 0;
    } else {
        return false;
    }
    return true;
}

void enterPressed()
{
    switch (page) {
    case Page::Home:
        graphics::menuHandler::homeBaseMenu();
        break;
    case Page::Nodes:
        if (selectedNode) {
            ChatId id;
            id.direct = true;
            id.peer = selectedNode;
            openChatWith(id, Page::Nodes);
        }
        break;
    case Page::Chats: {
        const auto ids = chatIds();
        if (chatList.sel < (int)ids.size())
            openChatWith(ids[chatList.sel], Page::Chats);
        else
            page = Page::SetChannels;
        break;
    }
    case Page::Settings:
        switch (setList.sel) {
        case 0:
            graphics::menuHandler::loraMenu();
            break;
        case 1:
            page = Page::SetChannels;
            break;
        case 2:
            page = Page::SetDevice;
            break;
        case 3:
            page = Page::SetNetwork;
            break;
        default:
            page = Page::SetTools;
            break;
        }
        break;
    case Page::SetChannels: {
        const auto used = usedChannels();
        if (chanList.sel < (int)used.size()) {
            editChannel = used[chanList.sel];
            chanItemList = ListState();
            page = Page::SetChannel;
        }
        break;
    }
    case Page::SetChannel:
        if (chanItemList.sel == 0) {
            ChatId id;
            id.channel = editChannel;
            openChatWith(id, Page::SetChannel);
        } else if (chanItemList.sel == 1) {
            graphics::menuHandler::showConfirmationBanner("Change MQTT uplink?", []() { toggleChannelFlag(false); });
        } else {
            graphics::menuHandler::showConfirmationBanner("Change MQTT downlink?", []() { toggleChannelFlag(true); });
        }
        break;
    case Page::SetDevice: {
        int item = devList.sel;
#if MESHTASTIC_EXCLUDE_GPS
        if (item >= 2)
            item++; // this build has no GPS entry
#endif
        if (item == 0)
            graphics::menuHandler::screenOptionsMenu();
        else if (item == 1)
            graphics::menuHandler::BuzzerModeMenu();
#if !MESHTASTIC_EXCLUDE_GPS
        else if (item == 2)
            graphics::menuHandler::GPSToggleMenu();
#endif
        else if (item == 3)
            graphics::menuHandler::homeBaseMenu();
        else
            graphics::menuHandler::powerMenu();
        break;
    }
    case Page::SetNetwork:
        if (netList.sel == 0) {
            graphics::menuHandler::showConfirmationBanner(
                config.bluetooth.enabled ? "Turn Bluetooth off?" : "Turn Bluetooth on?", []() {
                    // the same event BaseUI's own Bluetooth menu sends
                    InputEvent toggle = {};
                    toggle.inputEvent = static_cast<input_broker_event>(INPUT_BROKER_MSG_BLUETOOTH_TOGGLE);
                    toggle.kbchar = INPUT_BROKER_MSG_BLUETOOTH_TOGGLE;
                    inputBroker->injectInputEvent(&toggle);
                });
        } else if (netList.sel == 1) {
#if HAS_WIFI
            graphics::menuHandler::wifiToggleMenu();
#endif
        } else {
            graphics::menuHandler::showConfirmationBanner(
                moduleConfig.mqtt.enabled ? "Turn MQTT off\nand reboot?" : "Turn MQTT on\nand reboot?", []() {
                    moduleConfig.mqtt.enabled = !moduleConfig.mqtt.enabled;
                    service->reloadConfig(SEGMENT_MODULECONFIG);
                    rebootAtMsec = Time::timerEndsAtMillis(DEFAULT_REBOOT_SECONDS * 1000);
                });
        }
        break;
    case Page::SetTools:
        page = toolList.sel == 0 ? Page::Radar : Page::RfMonitor;
        break;
    default:
        break;
    }
}

void backPressed()
{
    switch (page) {
    case Page::Home:
        screen->setOn(false);
        break;
    case Page::SetChannel:
        page = Page::SetChannels;
        break;
    case Page::SetChannels:
    case Page::SetDevice:
    case Page::SetNetwork:
    case Page::SetTools:
        page = Page::Settings;
        break;
    case Page::Radar:
    case Page::RfMonitor:
        page = Page::SetTools;
        break;
    default:
        page = Page::Home;
        break;
    }
}

ListState *currentList(int &count)
{
    switch (page) {
    case Page::Nodes:
        count = sortedNodes().size();
        return &nodeList;
    case Page::Chats:
        count = chatIds().size() + 1;
        return &chatList;
    case Page::Settings:
        count = settingsItems().size();
        return &setList;
    case Page::SetChannels:
        count = usedChannels().size();
        return &chanList;
    case Page::SetChannel:
        count = channelEditItems().size();
        return &chanItemList;
    case Page::SetDevice:
        count = deviceItems().size();
        return &devList;
    case Page::SetNetwork:
        count = networkItems().size();
        return &netList;
    case Page::SetTools:
        count = toolItems().size();
        return &toolList;
    default:
        count = 0;
        return nullptr;
    }
}

// While typing, every key must arrive as text. Elsewhere the keyboard turns its arrow and esc keys into navigation.
void syncKeyboardMode()
{
    if (inputBroker)
        inputBroker->menuMode = !(page == Page::Chat && !graphics::NotificationRenderer::isOverlayBannerShowing());
}

#ifdef RIV_TOUCH
#include "RivUiTouchScreens.inc"
#endif

} // namespace

bool chatOpen()
{
    return page == Page::Chat;
}

void drawFrame(OLEDDisplay *display, OLEDDisplayUiState *state, int16_t x, int16_t y)
{
    (void)state;
    (void)x;
    (void)y;
    watchMessages();
    syncKeyboardMode();
#ifdef RIV_TOUCH
    layoutFor(display);
    hits.clear();
#endif
    area(0, 0, W, H, FG, BG);
    switch (page) {
    case Page::Home:
        drawHome(display);
        break;
    case Page::Nodes:
        drawNodes(display);
        break;
    case Page::Chats:
        drawChats(display);
        break;
    case Page::Chat:
        drawChat(display);
        break;
    case Page::Map:
        drawMap(display);
        break;
    case Page::Settings:
        drawListPage(display, "Settings", settingsItems(), setList);
        break;
    case Page::SetChannels:
        drawListPage(display, "< Channels", channelItems(), chanList);
        break;
    case Page::SetChannel:
        drawListPage(display, "< # " + channelName(editChannel), channelEditItems(), chanItemList);
        break;
    case Page::SetDevice:
        drawListPage(display, "< Device & Display", deviceItems(), devList);
        break;
    case Page::SetNetwork:
        drawListPage(display, "< Bluetooth / Wi-Fi / MQTT", networkItems(), netList);
        break;
    case Page::SetTools:
        drawListPage(display, "< Tools", toolItems(), toolList);
        break;
    case Page::Radar:
        drawRadar(display);
        break;
    case Page::RfMonitor:
        drawRfMonitor(display);
        break;
    }
    smallFont(display);
}

bool handleInput(const InputEvent *event)
{
#ifdef RIV_TOUCH
    return touchInput(event);
#endif
    Key key = Key::None;
    char c = 0;
    switch (event->inputEvent) {
    case INPUT_BROKER_UP:
    case INPUT_BROKER_UP_LONG:
        key = Key::Up;
        break;
    case INPUT_BROKER_DOWN:
    case INPUT_BROKER_DOWN_LONG:
        key = Key::Down;
        break;
    case INPUT_BROKER_LEFT:
        key = Key::Left;
        break;
    case INPUT_BROKER_RIGHT:
        key = Key::Right;
        break;
    case INPUT_BROKER_SELECT:
        key = Key::Enter;
        break;
    case INPUT_BROKER_CANCEL:
        key = Key::Back;
        break;
    case INPUT_BROKER_BACK:
        key = Key::Erase;
        break;
    case INPUT_BROKER_USER_PRESS: // the side button moves to the next tab
        if (page != Page::Chat) {
            gotoTab((activeTab() + 1) % 5);
            syncKeyboardMode();
            return true;
        }
        return false;
    case INPUT_BROKER_ANYKEY:
        if (event->kbchar >= 32 && event->kbchar <= 126) {
            key = Key::Char;
            c = static_cast<char>(event->kbchar);
        }
        break;
    default:
        break;
    }
    if (key == Key::None)
        return false;

    bool used = true;
    if (page == Page::Chat) {
        used = chatInput(key, c);
    } else if (key == Key::Char && c >= '3' && c <= '7') {
        gotoTab(c - '3');
    } else if ((page == Page::Map || page == Page::Radar) && mapInput(key, c)) {
        // zoom and pan
    } else {
        int count = 0;
        ListState *list = currentList(count);
        switch (key) {
        case Key::Up:
        case Key::Down:
            if (list) {
                list->move(key == Key::Up ? -1 : 1, count);
                if (page == Page::Nodes && count > 0)
                    selectedNode = sortedNodes()[list->sel]->num;
            }
            break;
        case Key::Left:
        case Key::Right:
            if (page == Page::Home || page == Page::Nodes || page == Page::Chats || page == Page::Settings)
                gotoTab(activeTab() + (key == Key::Left ? -1 : 1));
            else if (key == Key::Left)
                backPressed();
            break;
        case Key::Enter:
            enterPressed();
            break;
        case Key::Back:
        case Key::Erase: // the delete key also goes back outside the chat
            if (!(key == Key::Erase && page == Page::Home))
                backPressed();
            break;
        default:
            used = false;
            break;
        }
    }
    syncKeyboardMode();
    return used;
}

} // namespace rivui

#endif // RIV_CUSTOM_UI && HAS_SCREEN

#endif // __has_include(<pb.h>)
