#ifdef SERENITY_PET
#include <helpers/ui/PetScreen.h>
#include <helpers/ui/tdeck/Aquarium.h>
#endif
// The on-device chat for the LilyGo T-Deck (TDECK_DEVICE_UI builds): see helpers/ui/tdeck/UITask.h.
//
// Four tabs (Tank, Chats, Contacts, Device) and a conversation view, drawn at the screen's full 320x240
// and driven by the keyboard and trackball. Messages come from the web companion's history
// (FarscapeWeb) and are sent with MyMesh::webSend, so the web page and the device show the same
// conversations. Everything here runs on the main loop.

#if defined(FARSCAPE_WEB) && defined(TDECK_DEVICE_UI)

#include "MyMesh.h"
#include <helpers/ui/ScreenLayout.h>
#include <TDeckBoot.h>

#include <WiFi.h>
#include <esp_heap_caps.h>
#include <new>
#include <helpers/ui/tdeck/InputDelay.h>
#include <helpers/ui/tdeck/SerifFonts.h>
#include <helpers/ui/tdeck/RadioPresets.h>
#include <helpers/ui/tdeck/TextLayout.h>
#include <helpers/ui/CivilTime.h>

#ifndef TDECK_SCREEN_TIMEOUT_MS
  #define TDECK_SCREEN_TIMEOUT_MS 60000  // the screen's time-out until changed in Settings
#endif

namespace {

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t kBg = rgb(16, 18, 24);
constexpr uint16_t kBar = rgb(30, 34, 44);
constexpr uint16_t kText = rgb(232, 236, 242);
constexpr uint16_t kMuted = rgb(140, 148, 162);
constexpr uint16_t kAccent = rgb(90, 168, 255);
constexpr uint16_t kSelected = rgb(44, 54, 74);
constexpr uint16_t kMine = rgb(34, 78, 150);
constexpr uint16_t kTheirs = rgb(40, 45, 56);
constexpr uint16_t kWarn = rgb(255, 176, 64);
constexpr uint16_t kError = rgb(255, 96, 96);
constexpr uint16_t kGood = rgb(96, 204, 128);

uint16_t mix(uint16_t a, uint16_t b, int a_pct) {
  const int r = (((a >> 11) & 31) * a_pct + ((b >> 11) & 31) * (100 - a_pct)) / 100;
  const int g = (((a >> 5) & 63) * a_pct + ((b >> 5) & 63) * (100 - a_pct)) / 100;
  const int bl = ((a & 31) * a_pct + (b & 31) * (100 - a_pct)) / 100;
  return (uint16_t)((r << 11) | (g << 5) | bl);
}


constexpr int W = TDeckDisplay::kWidth;
constexpr int H = TDeckDisplay::kHeight;
constexpr int kHeaderH = 22;
constexpr int kFooterH = 12;
constexpr int kLineH = 17;   // a line of body text
constexpr int kAscent = 13;  // its baseline, below the line's top
constexpr int kSmallH = 10;  // a line of the built-in 6x8 font
constexpr int kPadX = 6;
constexpr int kPadY = 3;
constexpr int kGap = 4;
constexpr int kDraftLines = 3;
constexpr int kMaxLines = 24;      // lines of one message
constexpr int kMaxDirect = 48;     // direct conversations in the chat list
constexpr int kDeviceActions = 5;
constexpr int kDeviceRowH = 22;

// Touch: what a tap at a place on the screen does, recorded while drawing.
enum HitKind : uint8_t {
  kHitTank, kHitTab, kHitRow, kHitButton, kHitBlock, kHitToast, kHitSetting, kHitPreset,
  kHitQuick, kHitQuickClose
};
enum Button : int16_t {
  kBtnLatest, kBtnSend, kBtnBack, kBtnOk, kBtnCancel, kBtnQuick
};
struct Hit {
  int16_t x, y, w, h;
  uint8_t kind;
  int16_t arg;
};
constexpr int kMaxHits = 160;
constexpr int kDragStart = 8;       // pixels a finger moves before a touch is a drag rather than a tap
// Touch calibration: screen x = c[0]*u + c[1]*v + c[2], y = c[3]*u + c[4]*v + c[5] for the controller's (u, v).
const char* const kCalibFile = "/tdeck_touch";
const int16_t kCalX[3] = {30, 290, 30};
const int16_t kCalY[3] = {50, 50, 200};
constexpr uint32_t kMinSaneEpoch = 1735689600;  // 2025-01-01
constexpr unsigned long kFrameMs = 33;
constexpr unsigned long kWakeIgnoreMs = 300;    // input right after waking the screen only wakes it

// Smoothed serif type (tools/build-tdeck-fonts.py), blended into the frame buffer by drawText.
using Font = aafont::Font;
const Font* const kBody = &aafont::kSerif15;
const Font* const kBold = &aafont::kSerifBold15;
const Font* const kSmall = &aafont::kSerif11;

// A font with the line height and baseline used for it.
struct Type {
  const Font* font;
  int line;    // from one line's top to the next
  int ascent;  // the baseline, below the line's top
};

// Text sizes for conversation lists and messages.
struct TextSize {
  const char* name;
  Type meta;   // names, times and other small text among the messages
  Type body;   // message text
  Type title;  // names in the lists
  int row_h;   // a row of the Chats and Contacts lists
};
const TextSize kTextSizes[] = {
    {"Normal", {&aafont::kSerif11, 12, 9}, {&aafont::kSerif15, 17, 13}, {&aafont::kSerifBold15, 17, 13}, 38},
    {"Large", {&aafont::kSerif15, 16, 13}, {&aafont::kSerif20, 22, 17}, {&aafont::kSerifBold20, 22, 17}, 50},
    {"Extra large", {&aafont::kSerif20, 22, 17}, {&aafont::kSerif29, 31, 24}, {&aafont::kSerifBold29, 31, 24}, 66},
};
constexpr int kTextSizeCount = sizeof(kTextSizes) / sizeof(kTextSizes[0]);

// Settings (Device, Settings), kept in SPIFFS.
const char* const kSettingsFile = "/tdeck_settings";
const unsigned long kTimeouts[] = {30000, 60000, 120000, 300000, 600000, 0};  // 0: never
const char* const kTimeoutNames[] = {"30 seconds", "1 minute", "2 minutes", "5 minutes", "10 minutes", "Never"};
constexpr int kTimeoutCount = sizeof(kTimeouts) / sizeof(kTimeouts[0]);
const char* const kBallNames[] = {"Slow", "Normal", "Fast"};
constexpr int kBallCount = 3;
// Brightness in eight steps of the backlight's sixteen levels.
constexpr int kBrightSteps = 8;
int brightLevel(int step) { return (step + 1) * TDeckDisplay::kBrightnessLevels / kBrightSteps; }
const char* const kKeyLightNames[] = {"Off", "Low", "Medium", "High"};
const uint8_t kKeyLight[] = {0, 40, 120, 255};
constexpr int kKeyLightCount = 4;
enum SettingRow : uint8_t {
  kSetRadio, kSetText, kSetBright, kSetKeys, kSetTimeout, kSetWake, kSetPopups, kSetClock, kSetZone, kSetTime,
  kSetBall, kSetTouch, kSetCalib, kSetReset,
#ifdef SERENITY_PET
  kSetTank,
#endif
  kSettingRows,
#ifdef SERENITY_PET
  kPetOn, kPetFeed, kPetClean, kPetColour, kPetHosting, kPetPeer, kPetTravel, kPetReturn, kPetBreed, kPetHatch,
#endif
};
constexpr int kSettingRowH = 22;
constexpr int kSettingVisible = (H - kHeaderH - 2 - kFooterH) / kSettingRowH;
// Quick settings (hold the trackball, or tap the clock and battery): brightness, keyboard light, screen off.
enum QuickRow : uint8_t { kQuickBright, kQuickKeys, kQuickTank, kQuickOff, kQuickSettings, kQuickRows };
constexpr int kQuickRowH = 30;
constexpr int kPresetRowH = 26;
constexpr int kPresetRows = (H - kHeaderH - kFooterH) / kPresetRowH;

struct Options {
  uint8_t text = 0;
  uint8_t timeout = 1;  // a minute
  uint8_t wake = 1;     // new messages light the screen
  uint8_t popups = 1;   // and show at the bottom
  uint8_t ball = 1;
  uint8_t touch = 1;
  uint8_t bright = 7;   // kBrightSteps - 1: full
  uint8_t keys = 0;     // keyboard light off, as the keyboard starts
  uint8_t clock12 = 0;
};

uint8_t defaultTimeout() {
  for (int i = 0; i < kTimeoutCount; i++) {
    if (kTimeouts[i] == (unsigned long)TDECK_SCREEN_TIMEOUT_MS) return (uint8_t)i;
  }
  return 1;
}

// The big bubble's type: the largest that fits the message.
const Type kBigTypes[] = {
    {&aafont::kSerif40, 41, 31}, {&aafont::kSerif29, 31, 24}, {&aafont::kSerif20, 22, 17}, {&aafont::kSerif15, 17, 13}};
constexpr int kBigTypeCount = sizeof(kBigTypes) / sizeof(kBigTypes[0]);

enum ConvKind : uint8_t { kChannel = 0, kDm = 1, kRoom = 2 };
enum Screen : uint8_t {
  kTank = 0, kChats = 1, kContacts = 2, kDevice = 3, kConvo = 4, kPrompt = 5, kCalib = 6, kSettings = 7, kPresets = 8
};
constexpr int kTabs = 4;
enum PromptFor : uint8_t { kWifiName, kWifiPassword, kCommand, kTimeZone, kDateTime };

struct Conv {
  uint8_t kind;
  uint8_t channel;
  uint8_t key[PUB_KEY_SIZE];
  char name[33];     // screen text
  uint32_t last_seq; // newest message, 0 for none
  uint32_t last_ts;
  uint32_t read_seq; // newest message read here
  uint16_t unread;
  char preview[64];  // screen text
};

struct ContactRow {
  uint8_t key[PUB_KEY_SIZE];
  char name[33];  // screen text
  uint8_t type;
  bool routed;
  bool fav;
  uint32_t heard;
};

int charWidth(void* ctx, char c) {
  const Font* f = static_cast<const Font*>(ctx);
  const uint8_t u = (uint8_t)c;  // kMissing (0x7F) is the font's box
  if (u < f->first || u > f->last) return 0;
  return f->glyphs[u - f->first].advance;
}

int textWidth(const Font* f, const char* s, size_t len = (size_t)-1) {
  return textlayout::textWidth(s, len, charWidth, (void*)f);
}

// The frame buffer while a page is drawn, for blending smoothed text into it; null draws text unsmoothed.
uint16_t* g_frame = nullptr;

uint16_t blend(uint16_t bg, uint16_t fg, int a) {  // a: 0-15
  const int r = ((fg >> 11) * a + (bg >> 11) * (15 - a)) / 15;
  const int g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (15 - a)) / 15;
  const int b = ((fg & 31) * a + (bg & 31) * (15 - a)) / 15;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// Draws screen text with its baseline at y. Returns the x after it.
int drawText(Adafruit_GFX& g, const Font* f, int x, int y, const char* s, uint16_t color, size_t len = (size_t)-1) {
  for (size_t i = 0; i < len && s[i] != 0; i++) {
    const uint8_t u = (uint8_t)s[i];
    if (u < f->first || u > f->last) continue;
    const aafont::Glyph& gl = f->glyphs[u - f->first];
    const uint8_t* bits = f->bitmap + gl.offset;
    const int x0 = x + gl.dx, y0 = y + gl.dy;
    for (int row = 0; row < gl.h; row++) {
      const int py = y0 + row;
      if (py < 0 || py >= H) continue;
      for (int col = 0; col < gl.w; col++) {
        const int px = x0 + col;
        if (px < 0 || px >= W) continue;
        const int k = row * gl.w + col;
        const int a = (k & 1) ? (bits[k >> 1] & 15) : (bits[k >> 1] >> 4);
        if (a == 0) continue;
        if (g_frame != nullptr) {
          uint16_t& d = g_frame[py * W + px];
          d = a == 15 ? color : blend(d, color, a);
        } else if (a >= 8) {
          g.drawPixel(px, py, color);
        }
      }
    }
    x += gl.advance;
  }
  return x;
}

// Draws text cut to max_w, ending in "..." when it had to be cut.
int drawClipped(Adafruit_GFX& g, const Font* f, int x, int y, const char* s, int max_w, uint16_t color) {
  if (textWidth(f, s) <= max_w) return drawText(g, f, x, y, s, color);
  const int dots = textWidth(f, "...");
  size_t n = 0;
  int w = 0;
  while (s[n] != 0 && w + charWidth((void*)f, s[n]) <= max_w - dots) w += charWidth((void*)f, s[n++]);
  x = drawText(g, f, x, y, s, color, n);
  return drawText(g, f, x, y, "...", color);
}

void drawRight(Adafruit_GFX& g, const Font* f, int right, int y, const char* s, uint16_t color) {
  drawText(g, f, right - textWidth(f, s), y, s, color);
}

void drawCentered(Adafruit_GFX& g, const Font* f, int y, const char* s, uint16_t color) {
  drawText(g, f, (W - textWidth(f, s)) / 2, y, s, color);
}

void screenText(const char* utf8, char* out, size_t cap) {
  textlayout::toScreenText(utf8, out, cap);
}

bool containsNoCase(const char* hay, const char* needle) {
  if (needle[0] == 0) return true;
  for (; *hay != 0; hay++) {
    size_t i = 0;
    while (needle[i] != 0 && hay[i] != 0 && tolower((uint8_t)hay[i]) == tolower((uint8_t)needle[i])) i++;
    if (needle[i] == 0) return true;
  }
  return false;
}

// Settings, Clock: 12-hour times ("9:05pm") rather than 24-hour ("21:05").
bool g_clock12 = false;

void formatHM(int hour, int minute, char* out, size_t n) {
  if (g_clock12) snprintf(out, n, "%d:%02d%s", (hour + 11) % 12 + 1, minute, hour < 12 ? "am" : "pm");
  else snprintf(out, n, "%02d:%02d", hour, minute);
}

// Seconds since 1970 for a date and time in a time zone (minutes east of UTC).
uint32_t toEpoch(int year, int month, int day, int hour, int minute, int tz) {
  // days from civil (Howard Hinnant's algorithm)
  year -= month <= 2;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const unsigned yoe = (unsigned)(year - era * 400);
  const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int64_t days = (int64_t)era * 146097 + (int64_t)doe - 719468;
  return (uint32_t)(days * 86400 + hour * 3600 + minute * 60 - (int64_t)tz * 60);
}

// "UTC", "UTC+10", "UTC-3:30"
void formatZone(int minutes, char* out, size_t n) {
  if (minutes == 0) {
    snprintf(out, n, "UTC");
    return;
  }
  const int a = minutes < 0 ? -minutes : minutes;
  if (a % 60 == 0) snprintf(out, n, "UTC%c%d", minutes < 0 ? '-' : '+', a / 60);
  else snprintf(out, n, "UTC%c%d:%02d", minutes < 0 ? '-' : '+', a / 60, a % 60);
}

// "12:34" today, "Mon" (or "Mon 12:34") this week, else "3 Dec".
void formatTime(uint32_t t, uint32_t now, int tz, bool with_time, char* out, size_t n) {
  static const char* const kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  if (t < kMinSaneEpoch) {
    snprintf(out, n, "%s", with_time ? "--:--" : "");
    return;
  }
  const localtime_ui::Civil c = localtime_ui::civil(t, tz);
  const localtime_ui::Civil today = localtime_ui::civil(now, tz);
  char hm[12];
  formatHM(c.hour, c.minute, hm, sizeof(hm));
  if (now < kMinSaneEpoch || (c.year == today.year && c.month == today.month && c.day == today.day)) {
    snprintf(out, n, "%s", hm);
  } else if (t + 6 * 86400UL > now && t < now) {
    if (with_time) snprintf(out, n, "%s %s", kDays[c.weekday], hm);
    else snprintf(out, n, "%s", kDays[c.weekday]);
  } else {
    if (with_time) snprintf(out, n, "%d %s %s", c.day, kMonths[c.month - 1], hm);
    else snprintf(out, n, "%d %s", c.day, kMonths[c.month - 1]);
  }
}

void* allocate(size_t bytes) {
  void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (p == nullptr) p = heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
  if (p != nullptr) memset(p, 0, bytes);
  return p;
}

int compareConvs(const void* a, const void* b) {
  const Conv* x = static_cast<const Conv*>(a);
  const Conv* y = static_cast<const Conv*>(b);
  if (x->last_seq != y->last_seq) return x->last_seq > y->last_seq ? -1 : 1;  // newest first
  if (x->kind != y->kind) return x->kind < y->kind ? -1 : 1;                   // then channels in slot order
  return (int)x->channel - (int)y->channel;
}

int compareContacts(const void* a, const void* b) {
  const ContactRow* x = static_cast<const ContactRow*>(a);
  const ContactRow* y = static_cast<const ContactRow*>(b);
  if (x->fav != y->fav) return x->fav ? -1 : 1;                    // favourites first, as on the web page
  if (x->heard != y->heard) return x->heard > y->heard ? -1 : 1;  // then most recently heard
  return strcasecmp(x->name, y->name);
}

}  // namespace

struct UITask::State {
  MyMesh* mesh = nullptr;
  TDeckDisplay* display = nullptr;
  mesh::MainBoard* board = nullptr;
  TDeckInput input;

  Screen screen = kChats;
  Screen tab = kChats;
  bool dirty = true;
  unsigned long last_render = 0;
  unsigned long last_input = 0;
  bool idle_off = false;
  bool clock_visible = false;
  bool inverted = false;
  uint32_t clock_minute = 0;
  unsigned long next_clock_check = 0;
  bool awake() const { return display->backlightOn() && !clock_visible; }
  tdeck::InputDelay wake_delay;
  unsigned long next_status = 0;
  unsigned long next_battery = 0;
  unsigned long contacts_built = 0;
  int contacts_total = -1;  // the radio's contact count when the list was built
  uint32_t contacts_rev = 0;  // and its contacts change count
  uint32_t status_sig = 0;
  uint16_t battery_mv = 0;

  // Lists. `visible` holds the indexes shown after the search filter.
  Conv* convs = nullptr;
  int conv_count = 0;
  ContactRow* contacts = nullptr;
  int contact_count = 0;
  int16_t* visible = nullptr;
  int visible_count = 0;
  int sel[kTabs] = {};
  int top[kTabs] = {};
  Conv sel_conv = {};  // the selected chat, kept selected when the list reorders
  bool has_sel_conv = false;
  char filter[24] = {0};


  // The open conversation.
  Conv open = {};
  bool has_open = false;
  int scroll = 0;  // pixels scrolled up from the newest message
  int16_t* msg_idx = nullptr;
  char draft[MAX_TEXT_LEN + 1] = {0};
  int draft_len = 0;

  Options opt;
  int settings_sel = 0, settings_top = 0;
  bool reset_armed = false;  // Reset settings asks for a second click
  bool quick = false;        // the quick settings panel is open
#if defined(FARSCAPE_MQTT_BRIDGE)
  // Typing "skippy" on the Device screen shows the row that turns the hidden /mqtt web page on and off (until the
  // next restart; the bridge itself keeps its settings).
  char secret_keys[7] = {0};
  bool mqtt_shown = false;
#endif
  int quick_sel = 0;
  Screen prompt_from = kDevice;  // where a prompt goes back to
  int preset_sel = 0, preset_top = 0;
  int preset_armed = -1;     // a preset asks for a second click before the radio changes
  Screen calib_from = kDevice;

  // Sizes that follow the text size (see kTextSizes and applyTextSize).
  int text_size = 0;
  Type meta = kTextSizes[0].meta, body = kTextSizes[0].body, title = kTextSizes[0].title;
  int row_h = 38, list_rows = 4;
  int bubble_w = 250, scroll_step = 34;

  // Touch
  TDeckTouch touch;
  Hit hits[kMaxHits];
  int n_hits = 0;
  float cal[6] = {0, 0, 0, 0, 0, 0};
  bool touch_down = false, touch_swallow = false, touch_drag = false, touch_pinch = false;
  int touch_x0 = 0, touch_y0 = 0;
  TDeckTouch::Point touch_raw0 = {0, 0};
  enum DragKind : uint8_t {
    kDragNone, kDragList, kDragConvo, kDragPresets, kDragSettings
  } drag = kDragNone;
  int drag_v0 = 0;
  int calib_step = 0;
  TDeckTouch::Point calib_raw[3] = {};

  PromptFor prompt_for = kCommand;
  char prompt[64] = {0};
  int prompt_len = 0;
  char wifi_name[33] = {0};

  char toast[160] = {0};
  uint16_t toast_color = kText;
  unsigned long toast_until = 0;

  // Scratch space for laying out one message.
  char text[3 * MAX_TEXT_LEN + 8];
  textlayout::Line lines[kMaxLines];

  // ---------- read marks

  // Read marks are kept on the device and shared with every browser showing the web page.
  uint32_t readMark(const Conv& c) const { return mesh->farscape.readMark(c.kind == kChannel, c.channel, c.key); }

  void markRead(const Conv& c, uint32_t seq) { mesh->farscape.markRead(c.kind == kChannel, c.channel, c.key, seq); }

  // ---------- conversations

  static bool sameConv(const Conv& a, const Conv& b) {
    if ((a.kind == kChannel) != (b.kind == kChannel)) return false;
    return a.kind == kChannel ? a.channel == b.channel : memcmp(a.key, b.key, PUB_KEY_SIZE) == 0;
  }

  static bool inConv(const Conv& c, const FarscapeMsg* m) {
    if (m->kind == FarscapeMsg::CHANNEL) return c.kind == kChannel && m->channel == c.channel;
    if (m->kind == FarscapeMsg::DIRECT) return c.kind != kChannel && memcmp(m->peer, c.key, PUB_KEY_SIZE) == 0;
    return false;
  }

  void setPreview(Conv& c, const FarscapeMsg* m) {
    char raw[sizeof(m->name) + MAX_TEXT_LEN + 8];
    if (m->out) snprintf(raw, sizeof(raw), "You: %s", m->text);
    else if (c.kind != kDm && m->name[0] != 0) snprintf(raw, sizeof(raw), "%s: %s", m->name, m->text);
    else snprintf(raw, sizeof(raw), "%s", m->text);
    screenText(raw, c.preview, sizeof(c.preview));
    for (char* p = c.preview; *p != 0; p++) {
      if (*p == '\n') *p = ' ';
    }
  }

  // Every channel, and the direct conversations in the history, newest first.
  void buildChats() {
    FarscapeWeb& web = mesh->farscape;
    const int cap = MAX_GROUP_CHANNELS + kMaxDirect;
    int n = 0;
    int16_t channel_conv[MAX_GROUP_CHANNELS];
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
      channel_conv[i] = -1;
      ChannelDetails ch;
      if (!mesh->getChannel(i, ch) || ch.name[0] == 0) continue;
      Conv& c = convs[n];
      memset(&c, 0, sizeof(c));
      c.kind = kChannel;
      c.channel = i;
      screenText(ch.name, c.name, sizeof(c.name));
      c.read_seq = readMark(c);
      channel_conv[i] = n++;
    }
    const int first_direct = n;
    for (int i = web.historyCount() - 1; i >= 0; i--) {
      const FarscapeMsg* m = web.historyAt(i);
      int ci = -1;
      if (m->kind == FarscapeMsg::CHANNEL) {
        if (m->channel < MAX_GROUP_CHANNELS) ci = channel_conv[m->channel];
      } else if (m->kind == FarscapeMsg::DIRECT) {
        for (int k = first_direct; k < n; k++) {
          if (memcmp(convs[k].key, m->peer, PUB_KEY_SIZE) == 0) {
            ci = k;
            break;
          }
        }
        if (ci < 0 && n < cap) {
          Conv& c = convs[n];
          memset(&c, 0, sizeof(c));
          memcpy(c.key, m->peer, PUB_KEY_SIZE);
          ContactInfo* contact = mesh->lookupContactByPubKey(m->peer, PUB_KEY_SIZE);
          c.kind = contact != nullptr && contact->type == ADV_TYPE_ROOM ? kRoom : kDm;
          screenText(contact != nullptr ? contact->name : m->name, c.name, sizeof(c.name));
          c.read_seq = readMark(c);
          ci = n++;
        }
      }
      if (ci < 0) continue;
      Conv& c = convs[ci];
      if (c.last_seq == 0) {
        c.last_seq = m->seq;
        c.last_ts = m->ts;
        setPreview(c, m);
      }
      if (!m->out && m->seq > c.read_seq) c.unread++;
    }
    qsort(convs, n, sizeof(Conv), compareConvs);
    conv_count = n;
  }

  // Every saved contact, as the web page and the apps list them: favourites first, then most recently heard.
  void buildContacts() {
    int n = 0;
    ContactInfo c;
    const int total = mesh->getNumContacts();
    for (int i = 0; i < total && n < MAX_CONTACTS; i++) {
      if (!mesh->getSavedContact(i, c)) continue;
      ContactRow& r = contacts[n++];
      r.fav = c.isFav();
      memcpy(r.key, c.id.pub_key, PUB_KEY_SIZE);
      screenText(c.name, r.name, sizeof(r.name));
      r.type = c.type;
      r.routed = c.out_path_len != OUT_PATH_UNKNOWN;
      r.heard = c.last_advert_timestamp;
    }
    qsort(contacts, n, sizeof(ContactRow), compareContacts);
    contact_count = n;
    contacts_built = millis();
    contacts_total = total;
    contacts_rev = mesh->farscape.contactsRev();
  }

  int totalUnread() const {
    int n = 0;
    for (int i = 0; i < conv_count; i++) n += convs[i].unread;
    return n;
  }

  // Fills `visible` for the current tab, and keeps the selection in range and on screen.
  void filterList() {
    visible_count = 0;
    if (screen == kChats) {
      int keep = -1;
      for (int i = 0; i < conv_count; i++) {
        if (!containsNoCase(convs[i].name, filter)) continue;
        if (has_sel_conv && keep < 0 && sameConv(convs[i], sel_conv)) keep = visible_count;
        visible[visible_count++] = i;
      }
      if (keep >= 0) sel[kChats] = keep;
    } else if (screen == kContacts) {
      for (int i = 0; i < contact_count; i++) {
        if (containsNoCase(contacts[i].name, filter)) visible[visible_count++] = i;
      }
    }
    if (screen == kChats || screen == kContacts) clampSelection(visible_count);
  }

  void clampSelection(int count) {
    int& s = sel[tab];
    int& t = top[tab];
    if (s >= count) s = count - 1;
    if (s < 0) s = 0;
    if (s < t) t = s;
    if (s >= t + list_rows) t = s - list_rows + 1;
    if (t < 0) t = 0;
  }

  void rememberSelectedConv() {
    if (screen == kChats && sel[kChats] < visible_count) {
      sel_conv = convs[visible[sel[kChats]]];
      has_sel_conv = true;
    }
  }

  // ---------- actions

  void showToast(const char* text, uint16_t color, unsigned long ms = 3000) {
    screenText(text, toast, sizeof(toast));
    toast_color = color;
    toast_until = millis() + ms;
    dirty = true;
  }

  void wake() {
    last_input = millis();
    if (!awake()) {
      idle_off = false;
      clock_visible = false;
      display->setBacklight(true);
      input.setKeyboardLight(kKeyLight[opt.keys]);
      display->invalidate();  // send the whole screen again, in case the panel lost anything while dark
      dirty = true;
    }
  }

  // The screen and the keyboard's light go off; any key, click or touch brings them back.
  void showClock() {
    if (clock_visible && (long)(millis() - next_clock_check) < 0) return;
    #ifdef SERENITY_PET
    next_clock_check = millis() + (pet.s.enabled ? 250 : 1000);

#else
    next_clock_check = millis() + 1000;
#endif
    const uint32_t t = now();
    const int tz = mesh->farscape.tzMinutes();
    const uint32_t minute = t / 60 + tz;
    if (clock_visible && minute == clock_minute
#ifdef SERENITY_PET
        && !pet.s.enabled
#endif
       ) return;
    clock_visible = true;
    clock_minute = minute;
    input.setKeyboardLight(0);
    char text[12];
    formatTime(t, t, tz, true, text, sizeof(text));
    display->startFrame(kBg);
    display->setColor(kText);
#ifdef SERENITY_PET
    if (pet.s.enabled) {
      drawPet(*display,text,-1);
      display->endFrame();
      return;
    }
#endif
    if (!mesh->getNodePrefs()->ui_dashboard) {
      screen::fullClock(*display, text, 0, 0);
    } else {
      display->setTextSize(8);
      display->drawTextCentered(W / 2, H / 2 - 32, text);
      display->setTextSize(2);
      char info[40];
      int pct = screen::battery(battery_mv);
      if (pct >= 0) snprintf(info, sizeof(info), "%d%%", pct);
      else strcpy(info, "--");
      display->drawTextLeftAlign(12, 14, info);
      if (WiFi.status() == WL_CONNECTED) snprintf(info, sizeof(info), "%d dBm", WiFi.RSSI());
      else strcpy(info, "Offline");
      display->drawTextRightAlign(W-12, 14, info);
      int unread = 0;
      for (int i = 0; i < mesh->farscape.historyCount(); i++) {
        auto m = mesh->farscape.historyAt(i);
        if (!m->out && m->kind != FarscapeMsg::DELETED && m->seq > mesh->farscape.readMark(
            m->kind == FarscapeMsg::CHANNEL, m->channel, m->peer)) ++unread;
      }
      snprintf(info, sizeof(info), "%d unread", unread);
      display->drawTextCentered(W/2, H-38, info);
    }
    display->endFrame();
  }

  void sleepScreen() {
    clock_visible = false;
    display->setBacklight(false);
    input.setKeyboardLight(0);
  }

  void openConv(const Conv& c) {
    if (!has_open || !sameConv(c, open)) {
      draft[0] = 0;
      draft_len = 0;
    }
    open = c;
    has_open = true;
    scroll = 0;
    screen = kConvo;
  }

  void goTab(int t) {
    rememberSelectedConv();
    hatchArmed = 0;
    picker.close();
    tab = screen = (Screen)t;
    filter[0] = 0;
    if (screen == kContacts) buildContacts();
    filterList();  // `visible` belongs to the new tab before anything acts on it
  }

  void switchTab(int dir) { goTab(((int)tab + dir + kTabs) % kTabs); }

  int draftLimit(const Conv& c) const {
    if (c.kind == kChannel) return MAX_TEXT_LEN - (int)strlen(mesh->getNodeName()) - 2;
    return MAX_TEXT_LEN;
  }
  int draftLimit() const { return draftLimit(open); }

  // Sends `text` to conversation `c`. Returns true when the text should be cleared.
  bool sendTo(const Conv& c, char* text, int& len) {
    while (len > 0 && (text[len - 1] == ' ' || text[len - 1] == '\n')) text[--len] = 0;
    if (len == 0) return false;
    char dest[2 * PUB_KEY_SIZE + 2];
    if (c.kind == kChannel) {
      snprintf(dest, sizeof(dest), "c%d", c.channel);
    } else {
      dest[0] = 'd';
      mesh::Utils::toHex(&dest[1], c.key, PUB_KEY_SIZE);
    }
    int status = 0;
    const char* why = mesh->webSend(dest, text, len, &status);
    if (why != nullptr) {
      char msg[96];
      snprintf(msg, sizeof(msg), "Not sent: %s", why);
      showToast(msg, kError);
    }
    // A direct message that couldn't go out is in the history marked failed; anything else is kept to try again.
    if (why == nullptr || (c.kind != kChannel && status == 503)) {
      text[0] = 0;
      len = 0;
      return true;
    }
    return false;
  }

  void send() {
    if (sendTo(open, draft, draft_len)) scroll = 0;
  }

  void sendAdvert(bool flood) {
    char reply[96];
    int status = 0;
    mesh->handleWebApi(true, "advert", flood ? "flood=1" : "flood=0", "", 0, reply, sizeof(reply), &status);
    if (status == 200) showToast(flood ? "Advert sent across the mesh" : "Advert sent to nearby nodes", kGood);
    else showToast("Radio busy, try again", kError);
  }

  void startPrompt(PromptFor what) {
    if (screen != kPrompt) prompt_from = screen;
    prompt_for = what;
    prompt_len = 0;
    prompt[0] = 0;
    if (what == kWifiName) {
      StrHelper::strncpy(prompt, mesh->farscape.network().getWifiSSID(), sizeof(prompt));
    } else if (what == kTimeZone) {
      formatZone(mesh->farscape.tzMinutes(), prompt, sizeof(prompt));
      memmove(prompt, prompt + 3, strlen(prompt + 3) + 1);  // without "UTC"
      if (prompt[0] == 0) StrHelper::strncpy(prompt, "+0", sizeof(prompt));
    } else if (what == kDateTime && now() >= kMinSaneEpoch) {
      const localtime_ui::Civil c = localtime_ui::civil(now(), mesh->farscape.tzMinutes());
      snprintf(prompt, sizeof(prompt), "%04d-%02d-%02d %02d:%02d", c.year, c.month, c.day, c.hour, c.minute);
    }
    prompt_len = strlen(prompt);
    screen = kPrompt;
  }

  // Settings, Time zone and Date and time.
  void finishClockPrompt() {
    if (prompt_for == kTimeZone) {
      char cmd[48], reply[96];
      snprintf(cmd, sizeof(cmd), "set web.tz %s", prompt);
      mesh->farscape.handleCommand(cmd, reply, sizeof(reply));
      showToast(strncmp(reply, "OK", 2) == 0 ? "Time zone set" : reply, strncmp(reply, "OK", 2) == 0 ? kGood : kError,
                2500);
    } else {
      int y, mo, d, h, mi;
      if (sscanf(prompt, "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) != 5 || y < 2025 || y > 2099 || mo < 1 || mo > 12 ||
          d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59) {
        showToast("Use the form 2026-12-14 09:30", kError, 3000);
        return;  // stay in the prompt to fix it
      }
      mesh->getRTCClock()->setCurrentTime(toEpoch(y, mo, d, h, mi, mesh->farscape.tzMinutes()));
      showToast(mesh->farscape.network().hasTimeSync() ? "Clock set (network time will correct it)" : "Clock set",
                kGood, 2500);
    }
    screen = prompt_from;
  }

  void finishPrompt() {
    if (prompt_for == kTimeZone || prompt_for == kDateTime) {
      finishClockPrompt();
      return;
    }
    NetworkService& net = mesh->farscape.network();
    if (prompt_for == kWifiName) {
      if (prompt_len == 0) {
        net.setWifiSSID("");
        net.setWifiPassword("");
        showToast("Wi-Fi forgotten", kText);
        screen = prompt_from;
        return;
      }
      StrHelper::strncpy(wifi_name, prompt, sizeof(wifi_name));
      startPrompt(kWifiPassword);
      return;
    }
    if (prompt_for == kWifiPassword) {
      net.setWifiPassword(prompt);
      net.setWifiSSID(wifi_name);
      char msg[64];
      snprintf(msg, sizeof(msg), "Connecting to %s...", wifi_name);
      showToast(msg, kText);
      screen = prompt_from;
      return;
    }
    if (prompt_len > 0) {
      char reply[192];
      mesh->runCli(prompt, reply, sizeof(reply));
      showToast(reply[0] != 0 ? reply : "OK", kText, 6000);
    }
    screen = prompt_from;
  }

  // ---------- touch

  void addHit(int x, int y, int w, int h, uint8_t kind, int arg) {
    if (n_hits >= kMaxHits) return;
    hits[n_hits++] = Hit{(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, kind, (int16_t)arg};
  }

  // The last thing drawn at (x, y), allowing a few pixels around small targets.
  const Hit* hitAt(int x, int y) const {
    for (int pass = 0; pass < 2; pass++) {
      const int slack = pass == 0 ? 0 : 4;
      for (int i = n_hits - 1; i >= 0; i--) {
        const Hit& h = hits[i];
        if (x >= h.x - slack && x < h.x + h.w + slack && y >= h.y - slack && y < h.y + h.h + slack) return &h;
      }
    }
    return nullptr;
  }

  void drawButton(Adafruit_GFX& g, int x, int y, int w, int h, const char* label, int id, bool primary = false) {
    g.fillRoundRect(x, y, w, h, 4, primary ? kAccent : kSelected);
    drawText(g, kSmall, x + (w - textWidth(kSmall, label)) / 2, y + h / 2 + 4, label, primary ? kBg : kText);
    addHit(x, y, w, h, kHitButton, id);
  }

  void defaultCalibration() {
    // The controller reports the panel upright (240 x 320); the screen is turned to landscape. With
    // the panel at rotation 3 (LilyGo's own examples' landscape) x follows the long axis and y runs
    // against the short one; rotation 1 is the same turned round.
#if defined(DISPLAY_ROTATION) && DISPLAY_ROTATION == 1
    const float c[6] = {0, -1, W - 1, 1, 0, 0};
#else
    const float c[6] = {0, 1, 0, -1, 0, H - 1};
#endif
    memcpy(cal, c, sizeof(cal));
  }

  void loadCalibration() {
    defaultCalibration();
#if defined(ESP32)
    File f = SPIFFS.open(kCalibFile, "r");
    if (!f) return;
    char buf[160];
    const size_t n = f.readBytes(buf, sizeof(buf) - 1);
    f.close();
    buf[n] = 0;
    float c[6];
    if (sscanf(buf, "%f %f %f %f %f %f", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5]) == 6) memcpy(cal, c, sizeof(cal));
#endif
  }

  bool saveCalibration() {
#if defined(ESP32)
    File f = SPIFFS.open(kCalibFile, "w");
    if (!f) return false;
    f.printf("%.6f %.6f %.3f %.6f %.6f %.3f\n", cal[0], cal[1], cal[2], cal[3], cal[4], cal[5]);
    f.close();
#endif
    return true;
  }

  void applyTextSize(int size) {
    text_size = size < 0 || size >= kTextSizeCount ? 0 : size;
    const TextSize& t = kTextSizes[text_size];
    meta = t.meta;
    body = t.body;
    title = t.title;
    row_h = t.row_h;
    list_rows = (H - kHeaderH - kFooterH) / row_h;
    bubble_w = text_size == 0 ? 250 : W - 20;
    scroll_step = 2 * body.line;
    top[kChats] = top[kContacts] = 0;
    scroll = 0;
    dirty = true;
  }

  void applyOptions() {
    if (opt.text != text_size) applyTextSize(opt.text);
    input.setBallSpeed(opt.ball);
    display->setBrightness(brightLevel(opt.bright));
    if (awake()) input.setKeyboardLight(kKeyLight[opt.keys]);
    g_clock12 = opt.clock12 != 0;
    dirty = true;
  }

  void loadSettings() {
    opt.timeout = defaultTimeout();
#if defined(ESP32)
    File f = SPIFFS.open(kSettingsFile, "r");
    if (f) {
      char buf[64];
      const size_t n = f.readBytes(buf, sizeof(buf) - 1);
      f.close();
      buf[n] = 0;
      int v[9] = {0, 0, 0, 0, 0, 0, kBrightSteps - 1, 0, 0};
      const int got = sscanf(buf, "%d %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7],
                             &v[8]);
      if (got >= 6) {  // six in files from before brightness, keyboard light and the clock
        opt.text = v[0] >= 0 && v[0] < kTextSizeCount ? v[0] : 0;
        opt.timeout = v[1] >= 0 && v[1] < kTimeoutCount ? v[1] : defaultTimeout();
        opt.wake = v[2] != 0;
        opt.popups = v[3] != 0;
        opt.ball = v[4] >= 0 && v[4] < kBallCount ? v[4] : 1;
        opt.touch = v[5] != 0;
        opt.bright = v[6] >= 0 && v[6] < kBrightSteps ? v[6] : kBrightSteps - 1;
        opt.keys = v[7] >= 0 && v[7] < kKeyLightCount ? v[7] : 0;
        opt.clock12 = v[8] != 0;
      }
    }
#endif
    applyTextSize(opt.text);
    applyOptions();
  }

  bool saveSettings() {
#if defined(ESP32)
    File f = SPIFFS.open(kSettingsFile, "w");
    if (!f) return false;
    f.printf("%d %d %d %d %d %d %d %d %d\n", opt.text, opt.timeout, opt.wake, opt.popups, opt.ball, opt.touch,
             opt.bright, opt.keys, opt.clock12);
    f.close();
#endif
    return true;
  }

  unsigned long screenTimeoutMs() const { return kTimeouts[opt.timeout]; }

  // What a setting shows on the right.
#ifdef SERENITY_PET
  animals::Picker picker;
  enum TankAction { Markings = 9, Eyes, Surprise, TankDepth, GameHigh, GameLow, AdoptEgg, ChooseAnimal, EnableTank, PrevAction, NextAction };
  static constexpr int tankCount = animals::edition == 4 ? ChooseAnimal : ChooseAnimal+1;
  uint32_t hatchArmed = 0, adoptArmed = 0;
  int petPeer = -1;
  uint8_t petKey[32] = {};
#endif
  mutable char value_buf[32];
  const char* settingValue(int row) const {
    switch (row) {
      case kSetRadio: {
        const int p = currentPreset();
        return p >= 0 ? radiopresets::kPresets[p].title : "Custom";
      }
      case kSetText: return kTextSizes[opt.text].name;
      case kSetBright:
        snprintf(value_buf, sizeof(value_buf), "%d%%", brightLevel(opt.bright) * 100 / TDeckDisplay::kBrightnessLevels);
        return value_buf;
      case kSetKeys: return input.hasKeyboard() ? kKeyLightNames[opt.keys] : "No keyboard heard yet";
      case kSetClock: return opt.clock12 ? "12-hour" : "24-hour";
      case kSetZone:
        formatZone(mesh->farscape.tzMinutes(), value_buf, sizeof(value_buf));
        return value_buf;
      case kSetTime: {
        const uint32_t t = now();
        if (t < kMinSaneEpoch) return "Not set";
        static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                              "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        const localtime_ui::Civil c = localtime_ui::civil(t, mesh->farscape.tzMinutes());
        char hm[12];
        formatHM(c.hour, c.minute, hm, sizeof(hm));
        snprintf(value_buf, sizeof(value_buf), "%d %s %d  %s", c.day, kMonths[c.month - 1], c.year, hm);
        return value_buf;
      }
      case kSetTimeout: return kTimeoutNames[opt.timeout];
      case kSetWake: return opt.wake ? "On" : "Off";
      case kSetPopups: return opt.popups ? "On" : "Off";
      case kSetBall: return kBallNames[opt.ball];
      case kSetTouch: return opt.touch ? (touch.found() ? "On" : "On (not found)") : "Off";
#ifdef SERENITY_PET
      case kSetTank: return pet.s.enabled ? pet.life() : "Off";
      case kPetFeed:
        snprintf(value_buf,sizeof value_buf,"%u%%",pet.s.food);
        return pet.sleeping ? "Sleeping" : value_buf;
      case kPetClean: return pet.s.dirt ? "Needs cleaning" : "Clean";
      case kPetColour: {
        return pet.pigmentName(pet.body());
      }
      case kPetHosting: return pet.s.hosting ? "Open" : "Closed";
      case kPetPeer: {
        auto c = petPeer<0 ? nullptr : mesh->lookupContactByPubKey(petKey,32);
        if (!c) return "Select contact";
        snprintf(value_buf,sizeof value_buf,"%.18s",c->name);
        return value_buf;
      }
      case kPetTravel: return pet.result;
      case kPetBreed: return pet.s.pending ? "Egg ready" : pet.canBreed() ? "Ready" : "Two adults needed";
      case kPetHatch:
        if (!pet.canHatch()) return pet.s.pending ? "Finish visit" : "No egg";
        return hatchArmed && millis() - hatchArmed < 8000 ? "Confirm retirement" : "Raise next egg";
      case kPetReturn:
        if (pet.visitor != pet.Present) return "No guest";
        return pet.returning ? (!pet.returnPending(millis()) ? "Retry return" : "Returning") : pet.guest;
#endif
      case kSetReset: return reset_armed ? "Click again to reset" : "";
      default: return "";
    }
  }

  static uint8_t clampStep(uint8_t v, int dir, int count) {
    const int n = (int)v + (dir > 0 ? 1 : -1);
    return (uint8_t)(n < 0 ? 0 : n >= count ? count - 1 : n);
  }

  // Half an hour east (dir > 0) or west.
  void stepZone(int dir) {
    int tz = mesh->farscape.tzMinutes();
    // to the next half hour that way (from +5:45, east is +6 and west +5:30)
    const int below = tz >= 0 ? tz / 30 * 30 : -((-tz + 29) / 30 * 30);
    tz = dir > 0 ? below + 30 : (below == tz ? tz - 30 : below);
    if (tz < -12 * 60) tz = -12 * 60;
    if (tz > 14 * 60) tz = 14 * 60;
    char cmd[32], reply[64];
    const int a = tz < 0 ? -tz : tz;
    snprintf(cmd, sizeof(cmd), "set web.tz %c%d:%02d", tz < 0 ? '-' : '+', a / 60, a % 60);
    mesh->farscape.handleCommand(cmd, reply, sizeof(reply));
  }

  // Changes a setting to its next (dir > 0) or previous value, or runs it. `sideways`: from rolling or the
  // arrow keys rather than a click or tap.
  void changeSetting(int row, int dir, bool sideways = false) {
#ifdef SERENITY_PET
    if (row == kSetTank) { goTab(kTank); return; }
    if (row>=kPetOn && row<=kPetHatch) {
      reset_armed=false;
      if (row==kPetOn) {
        if (pet.phase!=pet.Home || pet.visitor==pet.Present || pet.visitor==pet.Reserved) {
          showToast("Finish the visit first",kWarn); return;
        }
        pet.s.enabled = true;
      } else if (!pet.s.enabled) {showToast("Enable Aquarium first",kWarn);return;}
      else if (row==kPetFeed) pet.feed();
      else if (row==kPetClean) pet.clean();
      else if (row==kPetColour && pet.phase==pet.Home) pet.changeColour(dir);
      else if (row==kPetHosting) pet.s.hosting=!pet.s.hosting;
      else if (row==kPetPeer) {
        int count=mesh->getNumContacts();
        ContactInfo c;
        for(int j=0;j<count;j++){
          petPeer=(petPeer+count+dir)%count;
          if(mesh->getSavedContact(petPeer,c) && c.type == ADV_TYPE_CHAT){
            memcpy(petKey,c.id.pub_key,32);
            return;
          }
        }
        petPeer=-1;
        showToast("Add a contact first",kWarn);
      } else if (row==kPetBreed && !sideways) {
        if (!pet.breed(esp_random())) showToast("Same species, adults, empty nest", kWarn);
      } else if (row==kPetHatch && !sideways && pet.canHatch()) {
        if (hatchArmed && millis() - hatchArmed < 8000) {
          pet.hatch(esp_random() | 1, millis());
          hatchArmed = 0;
        } else {
          hatchArmed = millis();
          showToast("Tap again to retire current pet", kWarn);
        }
      } else if (row==kPetReturn && !sideways) {
        if (!pet.returnGuest(millis())) showToast("No guest to return", kWarn);
      } else if (row==kPetTravel && !sideways) {
        if (pet.phase==pet.Recall) return;
        if (pet.phase!=pet.Home) pet.recall(millis());
        else if (pet.sleeping || pet.s.age<5) showToast("Wait for hatch or wake",kWarn);
        else if (petPeer<0 || !mesh->lookupContactByPubKey(petKey,32)) showToast("Choose a destination",kWarn);
        else {
          pet.setName(mesh->getNodePrefs()->node_name);
          pet.start(petKey,esp_random()|1,millis());
        }
      }
      pet.dirty=true;
      return;
    }
#endif
    const bool was_armed = reset_armed;
    reset_armed = false;
    auto step = [dir](uint8_t& v, int count) { v = (uint8_t)((v + count + (dir > 0 ? 1 : -1)) % count); };
    switch (row) {
      case kSetText: step(opt.text, kTextSizeCount); break;
      case kSetBright:
        // Clicks go round; rolling sideways stops at the ends.
        if (sideways) opt.bright = clampStep(opt.bright, dir, kBrightSteps);
        else step(opt.bright, kBrightSteps);
        break;
      case kSetKeys:
        if (sideways) opt.keys = clampStep(opt.keys, dir, kKeyLightCount);
        else step(opt.keys, kKeyLightCount);
        break;
      case kSetClock: opt.clock12 = !opt.clock12; break;
      case kSetZone:
        if (!sideways) {
          startPrompt(kTimeZone);
          return;
        }
        stepZone(dir);
        return;
      case kSetTime:
        startPrompt(kDateTime);
        return;
      case kSetTimeout: step(opt.timeout, kTimeoutCount); break;
      case kSetWake: opt.wake = !opt.wake; break;
      case kSetPopups: opt.popups = !opt.popups; break;
      case kSetBall: step(opt.ball, kBallCount); break;
      case kSetTouch: opt.touch = !opt.touch; break;
      case kSetCalib:
        startCalibration();
        return;
      case kSetRadio:
        openPresets();
        return;
      case kSetReset:
        if (!was_armed) {
          reset_armed = true;
          return;
        }
        opt = Options();
        opt.timeout = defaultTimeout();
        showToast("Settings reset", kGood, 1500);
        break;
      default: return;
    }
    applyOptions();
    mesh->getNodePrefs()->ui_auto_off_delay = screenTimeoutMs()/1000;
    mesh->getNodePrefs()->ui_font = opt.text;
    if (!saveSettings()) showToast("Changed, but it couldn't be saved", kWarn, 2000);
  }

  // The preset the radio is set to, or -1.
  int currentPreset() const {
    const NodePrefs* p = mesh->getNodePrefs();
    for (int i = 0; i < radiopresets::kPresetCount; i++) {
      const radiopresets::Preset& r = radiopresets::kPresets[i];
      if (fabsf(p->freq - r.freq) < 0.0005f && fabsf(p->bw - r.bw) < 0.0005f && p->sf == r.sf && p->cr == r.cr) {
        return i;
      }
    }
    return -1;
  }

  void openPresets() {
    const int cur = currentPreset();
    preset_sel = cur >= 0 ? cur : 0;
    preset_top = preset_sel > kPresetRows / 2 ? preset_sel - kPresetRows / 2 : 0;
    preset_armed = -1;
    screen = kPresets;
  }

  void showPresetSel() {
    const int max_top = radiopresets::kPresetCount - kPresetRows;
    if (preset_sel < preset_top) preset_top = preset_sel;
    if (preset_sel >= preset_top + kPresetRows) preset_top = preset_sel - kPresetRows + 1;
    if (preset_top > max_top) preset_top = max_top;
    if (preset_top < 0) preset_top = 0;
  }

  // Sets the radio as the MeshCore apps do: frequency, bandwidth, spreading factor and coding rate, saved and
  // used straight away, and the path hash size where the preset gives one.
  void applyPreset(int i) {
    const radiopresets::Preset& r = radiopresets::kPresets[i];
    NodePrefs* p = mesh->getNodePrefs();
    p->freq = r.freq;
    p->bw = r.bw;
    p->sf = r.sf;
    p->cr = r.cr;
    if (r.path_hash_size >= 1 && r.path_hash_size <= 3) p->path_hash_mode = r.path_hash_size - 1;
    mesh->savePrefs();
    radio_driver.setParams(p->freq, p->bw, p->sf, p->cr);
    mesh->pushSelfInfoToApp();  // a connected app shows the new radio settings
    preset_armed = -1;
    screen = kSettings;
    char msg[64];
    snprintf(msg, sizeof(msg), "Radio set to %s", r.title);
    showToast(msg, kGood, 2500);
  }

  // A first click (or tap) on a preset asks; a second one on the same preset sets the radio.
  void choosePreset(int i) {
    preset_sel = i;
    if (preset_armed == i) applyPreset(i);
    else preset_armed = i;
  }

  void handlePresets(int ev) {
    if (ev == TDeckInput::kUp || ev == TDeckInput::kDown) {
      preset_sel += ev == TDeckInput::kUp ? -1 : 1;
      if (preset_sel < 0) preset_sel = 0;
      if (preset_sel >= radiopresets::kPresetCount) preset_sel = radiopresets::kPresetCount - 1;
      preset_armed = -1;
      showPresetSel();
    } else if (ev == TDeckInput::kClick || ev == TDeckInput::kEnter || ev == TDeckInput::kRight) {
      choosePreset(preset_sel);
    } else if (ev == TDeckInput::kLeft || ev == TDeckInput::kBackspace) {
      screen = kSettings;
    }
  }

  void drawPresets(Adafruit_GFX& g) {
    const int cur = currentPreset();
    for (int r = 0; r < kPresetRows && preset_top + r < radiopresets::kPresetCount; r++) {
      const int i = preset_top + r;
      const radiopresets::Preset& p = radiopresets::kPresets[i];
      const int ry = kHeaderH + r * kPresetRowH;
      if (i == preset_sel) g.fillRect(0, ry, W, kPresetRowH, kSelected);
      if (i == preset_armed) g.drawRect(0, ry, W, kPresetRowH, kWarn);
      addHit(0, ry, W, kPresetRowH, kHitPreset, i);
      int x = drawClipped(g, kBody, 10, ry + 18, p.title, 160, i == cur ? kGood : kText);
      if (i == cur) drawText(g, kSmall, x + 6, ry + 17, "in use", kGood);
      char d[40];
      if (i == preset_armed) snprintf(d, sizeof(d), "Click again to use");
      else snprintf(d, sizeof(d), "%.3f SF%u BW%g CR%u", p.freq, (unsigned)p.sf, p.bw, (unsigned)p.cr);
      drawRight(g, kSmall, W - 8, ry + 17, d, i == preset_armed ? kWarn : kMuted);
      g.drawFastHLine(10, ry + kPresetRowH - 1, W - 20, kBar);
    }
    g.fillRect(0, 0, W, kHeaderH, kBar);
    const int x = drawText(g, kBold, 6, 16, "<", kMuted);
    drawText(g, kBold, x + 6, 16, "Radio preset", kText);
    drawStatus(g);
    addHit(0, 0, 150, kHeaderH, kHitButton, kBtnBack);
    const NodePrefs* np = mesh->getNodePrefs();
    char foot[64];
    if (preset_armed >= 0) snprintf(foot, sizeof(foot), "Click or tap again to set the radio; it changes at once");
    else snprintf(foot, sizeof(foot), "Now %.3f MHz SF%u BW%g CR%u", np->freq, (unsigned)np->sf, np->bw, (unsigned)np->cr);
    drawFooter(g, foot);
  }

  void openSettings() {
    settings_sel = 0;
    settings_top = 0;
    reset_armed = false;
    screen = kSettings;
  }

  // Rows with values: rolling sideways (or < and >) changes them. Elsewhere < goes back.
  static bool hasValue(int row) {
#ifdef SERENITY_PET
    if (row == kSetTank) return false;
#endif
    return row != kSetRadio && row != kSetTime && row != kSetCalib && row != kSetReset;
  }

  void showSettingSel() {
    if (settings_sel < settings_top) settings_top = settings_sel;
    if (settings_sel >= settings_top + kSettingVisible) settings_top = settings_sel - kSettingVisible + 1;
  }

  void handleSettings(int ev) {
    if (ev == TDeckInput::kUp) {
      if (settings_sel > 0) settings_sel--;
      reset_armed = false;
    } else if (ev == TDeckInput::kDown) {
      if (settings_sel < kSettingRows - 1) settings_sel++;
      reset_armed = false;
    } else if (ev == TDeckInput::kClick || ev == TDeckInput::kEnter) {
      changeSetting(settings_sel, 1);
    } else if ((ev == TDeckInput::kRight || ev == TDeckInput::kLeft) && hasValue(settings_sel)) {
      changeSetting(settings_sel, ev == TDeckInput::kRight ? 1 : -1, true);
    } else if (ev == TDeckInput::kRight) {
      changeSetting(settings_sel, 1);
    } else if (ev == TDeckInput::kLeft || ev == TDeckInput::kBackspace) {
      goTab(kDevice);
    }
    showSettingSel();
  }

  void drawSettings(Adafruit_GFX& g) {
    g.fillRect(0, 0, W, kHeaderH, kBar);
    const int x = drawText(g, kBold, 6, 16, "<", kMuted);
    drawText(g, kBold, x + 6, 16, "Settings", kText);
    drawStatus(g);
    addHit(0, 0, 150, kHeaderH, kHitButton, kBtnBack);
    static const char* const kLabels[kSettingRows] = {
        "Radio preset",   "Text size",     "Brightness",   "Keyboard light",  "Screen turns off after",
        "Wake for new messages", "New message pop-ups", "Clock", "Time zone", "Date and time",
        "Trackball speed", "Touch screen", "Calibrate the touch screen", "Reset settings",
#ifdef SERENITY_PET
        "Open Aquarium",
#endif
    };
    const int max_top = kSettingRows - kSettingVisible;
    if (settings_top > max_top) settings_top = max_top;
    if (settings_top < 0) settings_top = 0;
    for (int i = settings_top; i < kSettingRows && i < settings_top + kSettingVisible; i++) {
      const int ry = kHeaderH + 2 + (i - settings_top) * kSettingRowH;
      if (i == settings_sel) g.fillRect(0, ry, W, kSettingRowH, kSelected);
      addHit(0, ry, W, kSettingRowH, kHitSetting, i);
      drawText(g, kBody, 10, ry + 16, kLabels[i], kText);
      const char* v = settingValue(i);
      if (v[0] != 0) drawRight(g, kSmall, W - 10, ry + 14, v, i == kSetReset ? kWarn : kAccent);
      if (i < kSettingRows - 1) g.drawFastHLine(10, ry + kSettingRowH - 1, W - 20, kBar);
    }
    // Where the list is, when it doesn't all fit.
    const int track = kSettingVisible * kSettingRowH;
    const int bar_h = track * kSettingVisible / kSettingRows;
    const int bar_y = kHeaderH + 2 + (track - bar_h) * settings_top / (max_top > 0 ? max_top : 1);
    g.fillRect(W - 3, bar_y, 2, bar_h, kMuted);
    drawFooter(g, "Click: change   Roll sideways: adjust   Del: back");
  }

  void mapPoint(const TDeckTouch::Point& p, int& x, int& y) const {
    x = (int)lroundf(cal[0] * p.x + cal[1] * p.y + cal[2]);
    y = (int)lroundf(cal[3] * p.x + cal[4] * p.y + cal[5]);
  }

  void startCalibration() {
    calib_step = 0;
    calib_from = screen == kCalib ? calib_from : screen;
    screen = kCalib;
  }

  // Three taps on known places give the map from the controller to the screen (it may be turned or mirrored).
  void calibrationTap() {
    calib_raw[calib_step++] = touch_raw0;
    if (calib_step < 3) return;
    screen = calib_from;
    const float u0 = calib_raw[0].x, v0 = calib_raw[0].y, u1 = calib_raw[1].x, v1 = calib_raw[1].y,
                u2 = calib_raw[2].x, v2 = calib_raw[2].y;
    const float det = u0 * (v1 - v2) - v0 * (u1 - u2) + (u1 * v2 - u2 * v1);
    if (fabsf(det) < 100) {
      showToast("Those taps were too close together: try again", kError);
      return;
    }
    float c[6];
    for (int axis = 0; axis < 2; axis++) {
      const int16_t* t = axis == 0 ? kCalX : kCalY;
      const float x0 = t[0], x1 = t[1], x2 = t[2];
      c[3 * axis + 0] = (x0 * (v1 - v2) - v0 * (x1 - x2) + (x1 * v2 - x2 * v1)) / det;
      c[3 * axis + 1] = (u0 * (x1 - x2) - x0 * (u1 - u2) + (u1 * x2 - u2 * x1)) / det;
      c[3 * axis + 2] = (u0 * (v1 * x2 - v2 * x1) - v0 * (u1 * x2 - u2 * x1) + x0 * (u1 * v2 - u2 * v1)) / det;
    }
    memcpy(cal, c, sizeof(cal));
    showToast(saveCalibration() ? "Touch screen calibrated" : "Calibrated, but it couldn't be saved",
              saveCalibration() ? kGood : kWarn);
  }

  void pressButton(int id) {
    switch (id) {
      case kBtnLatest:
        if (screen == kConvo) scroll = 0;
        break;
      case kBtnQuick: openQuick(); break;
      case kBtnSend:
        if (screen == kConvo) send();
        break;
      case kBtnBack:
        if (screen == kSettings) goTab(kDevice);
        else if (screen == kPresets) screen = kSettings;
        else handleConvo(TDeckInput::kLeft);
        break;
      case kBtnOk: finishPrompt(); break;
      case kBtnCancel: screen = prompt_from; break;
    }
  }

  void tap(int x, int y) {
    if (screen == kCalib) {
      calibrationTap();
      return;
    }
    const Hit* h = hitAt(x, y);
    if (h == nullptr) return;
    switch (h->kind) {
      case kHitToast: toast[0] = 0; break;
      case kHitTank: tankAction(h->arg); break;
      case kHitTab: goTab(h->arg); break;
      case kHitRow:
        sel[tab] = h->arg;
        if (screen != kDevice) rememberSelectedConv();
        handleTab(TDeckInput::kClick);
        break;
      case kHitButton: pressButton(h->arg); break;
      case kHitPreset: choosePreset(h->arg); break;
      case kHitQuickClose: quick = false; break;
      case kHitQuick: quickChange(h->arg / 2, h->arg % 2 ? 1 : -1, true); break;
      case kHitSetting:
        if (h->arg != settings_sel) reset_armed = false;
        settings_sel = h->arg;
        changeSetting(h->arg, 1);
        break;
      default: break;
    }
  }

  void dragBegin(int x, int y, bool horizontal) {
    (void)x;
    drag = kDragNone;
    if ((screen == kChats || screen == kContacts) && !horizontal && y >= kHeaderH && y < H - kFooterH) {
      drag = kDragList;
      drag_v0 = top[tab];
    } else if (screen == kPresets && !horizontal && y >= kHeaderH) {
      drag = kDragPresets;
      drag_v0 = preset_top;
    } else if (screen == kSettings && !horizontal && y >= kHeaderH) {
      drag = kDragSettings;
      drag_v0 = settings_top;
    } else if (screen == kConvo && !horizontal && y >= kHeaderH) {
      drag = kDragConvo;
      drag_v0 = scroll;
    }
  }

  void dragMove(int dx, int dy) {
    switch (drag) {
      case kDragList: {
        int t = drag_v0 - dy / (row_h / 2) / 2;
        const int max_top = visible_count > list_rows ? visible_count - list_rows : 0;
        t = t < 0 ? 0 : t > max_top ? max_top : t;
        top[tab] = t;
        if (sel[tab] < t) sel[tab] = t;
        if (sel[tab] > t + list_rows - 1) sel[tab] = t + list_rows - 1;
        if (screen == kChats) rememberSelectedConv();
        break;
      }
      case kDragConvo: scroll = drag_v0 + dy > 0 ? drag_v0 + dy : 0; break;
      case kDragPresets: {
        int t = drag_v0 - dy / kPresetRowH;
        const int max_top = radiopresets::kPresetCount - kPresetRows;
        preset_top = t < 0 ? 0 : t > max_top ? max_top : t;
        preset_armed = -1;
        break;
      }
      case kDragSettings: {
        const int t = drag_v0 - dy / kSettingRowH;
        const int max_top = kSettingRows - kSettingVisible;
        settings_top = t < 0 ? 0 : t > max_top ? max_top : t;
        reset_armed = false;
        if (settings_sel < settings_top) settings_sel = settings_top;
        if (settings_sel >= settings_top + kSettingVisible) settings_sel = settings_top + kSettingVisible - 1;
        break;
      }
      default: break;
    }
  }

  void dragEnd() {
    drag = kDragNone;
  }

  // Called every loop with the fingers on the screen, in the controller's coordinates.
  void handleTouch(const TDeckTouch::Point* raw, int n) {
    if (n > 0) last_input = millis();
    if (!touch_down) {
      if (n == 0) return;
      touch_down = true;
      touch_drag = touch_pinch = false;
      touch_swallow = !awake();  // a touch that wakes the screen does nothing else
      if (touch_swallow) {
        wake();
        return;
      }
      touch_raw0 = raw[0];
      mapPoint(raw[0], touch_x0, touch_y0);
      return;
    }
    if (n == 0) {
      touch_down = false;
      if (touch_swallow) return;
      if (touch_drag) dragEnd();
      else if (!touch_pinch) tap(touch_x0, touch_y0);
      dirty = true;
      return;
    }
    if (touch_swallow) return;
    int x, y;
    mapPoint(raw[0], x, y);
    if (n >= 2) { touch_pinch = true; return; }
    if (touch_pinch) return;
    const int dx = x - touch_x0, dy = y - touch_y0;
    if (!touch_drag && (abs(dx) > kDragStart || abs(dy) > kDragStart)) {
      touch_drag = true;
      dragBegin(touch_x0, touch_y0, abs(dx) > abs(dy));
    }
    if (touch_drag) {
      dragMove(dx, dy);
      dirty = true;
    }
  }

  // ---------- input

  void handle(int ev) {
    if (ev == TDeckInput::kHold) {
      if (quick) quick = false;
      else openQuick();
      dirty = true;
      return;
    }
    if (quick) {
      handleQuick(ev);
      dirty = true;
      return;
    }
    switch (screen) {
      case kChats:
      case kContacts:
      case kTank: handleTank(ev); break;
      case kDevice: handleTab(ev); break;
      case kConvo: handleConvo(ev); break;
      case kPrompt: handlePrompt(ev); break;
      case kCalib:
        if (ev == TDeckInput::kLeft || ev == TDeckInput::kBackspace) screen = calib_from;
        break;
      case kSettings: handleSettings(ev); break;
      case kPresets: handlePresets(ev); break;
    }
    dirty = true;
  }

#if defined(FARSCAPE_MQTT_BRIDGE)
  bool mqttRowShown() const { return mqtt_shown || mesh->farscape.isMqttPageOn(); }
  void noteDeviceKey(char c) {
    const size_t n = sizeof(secret_keys) - 1;
    memmove(secret_keys, secret_keys + 1, n - 1);
    secret_keys[n - 1] = (char)tolower((unsigned char)c);
    secret_keys[n] = 0;
    if (strcmp(secret_keys, "skippy") == 0 && !mqttRowShown()) {
      mqtt_shown = true;
      sel[kDevice] = kDeviceActions;  // the new row
    }
  }
  void toggleMqttPage() {
    const bool on = !mesh->farscape.isMqttPageOn();
    mesh->setBridgeUnlocked(on);
    if (on) showToast("MQTT bridge page on: /mqtt on the web page", kGood, 3000);
    else showToast("MQTT bridge page hidden; the bridge carries on", kMuted, 2500);
  }
  int deviceActions() const { return kDeviceActions + (mqttRowShown() ? 1 : 0); }
#else
  int deviceActions() const { return kDeviceActions; }
#endif
  // Rows are a little shorter when the hidden row is shown, so the information above still fits.
  int deviceRowH() const { return deviceActions() > kDeviceActions ? kDeviceRowH - 3 : kDeviceRowH; }

  uint32_t tankFedAt = 0;
  static int tankRow(int button) {
    static constexpr int actions[] = {kPetFeed, kPetClean, kPetColour, kPetPeer, kPetTravel,
                                      kPetHosting, kPetReturn, kPetBreed, kPetHatch};
    return actions[button];
  }

  void tankAction(int button) {
    // Ignore a stale touch if another client switched the tank on or off.
    if (!pet.s.enabled) {
      picker.close();
      if (button == EnableTank) changeSetting(kPetOn, 1);
      sel[kTank] = 0;
      return;
    }
    if (button == PrevAction || button == NextAction) {
      handleTank(button == PrevAction ? TDeckInput::kUp : TDeckInput::kDown);
      return;
    }
    if (button < 0 || button >= tankCount) return;
    sel[kTank] = button;
    if (button == AdoptEgg) {
      if (pet.adoption != pet.Idle) { pet.cancelAdoption(); return; }
      auto c = petPeer < 0 ? nullptr : mesh->lookupContactByPubKey(petKey,32);
      if (!c || c->type != ADV_TYPE_CHAT || !strstr(c->name,"🥚")) { showToast("Select an egg companion first",kWarn); return; }
      if (!adoptArmed || millis()-adoptArmed>=8000) {
        adoptArmed=millis();
        showToast("Repeat to replace pet on adoption",kWarn);
      } else {
        adoptArmed=0;
        if (!pet.beginAdoption(petKey,millis(),esp_random(),esp_random())) showToast("Finish visit or hatch egg first",kWarn);
      }
      return;
    }
    adoptArmed=0;
    if (pet.adoption != pet.Idle) { showToast(pet.result,kWarn); return; }
    if (button == TankDepth) { pet.s.depth = !pet.s.depth; pet.dirty = true; return; }
    if (button == GameHigh || button == GameLow) {
      if (!pet.play(pet.playing() ? (button==GameHigh ? 1 : -1) : 0,esp_random())) showToast("Wait for hatch, wake or return",kWarn);
      return;
    }
    if (button >= Markings && button <= Surprise) {
      picker.close();
      hatchArmed = 0;
      if (pet.phase != pet.Home) { showToast("Recall first",kWarn); return; }
      if (button == Surprise) pet.randomColours(esp_random());
      else pet.cycleDetail(button == Eyes);
      return;
    }
    if (button == ChooseAnimal) {
      hatchArmed = 0;
      if (!pet.canChange()) { picker.close(); showToast("Finish visits and hatch eggs first",kWarn); return; }
      if (!picker.active()) picker.open(pet.species());
      else {
        int choice = picker.select(pet.species());
        if (choice >= 0) pet.selectAnimal(choice,esp_random());
      }
      return;
    }
    picker.close();
    int row = tankRow(button);
    if (row != kPetHatch) hatchArmed = 0;
    if (row == kPetHatch && !pet.canHatch()) {
      showToast("Need an egg and no active visit", kWarn);
      return;
    }
    if (row == kPetFeed) {
      if (!pet.visible() || pet.sleeping) {
        showToast("Feed when home and awake", kWarn);
        return;
      }
      tankFedAt = millis();
    }
    changeSetting(row, 1);
  }

  void handleTank(int ev) {
    int& index = sel[kTank];
    if (ev == TDeckInput::kLeft || ev == TDeckInput::kRight) switchTab(ev == TDeckInput::kLeft ? -1 : 1);
    else if (ev == TDeckInput::kBackspace && picker.active()) picker.close();
    else if (ev == TDeckInput::kBackspace) goTab(kChats);
    else if (ev == TDeckInput::kUp || ev == TDeckInput::kDown) {
      hatchArmed = 0;
      adoptArmed = 0;
      int dir = ev == TDeckInput::kUp ? -1 : 1;
      if (picker.active()) picker.move(dir);
      else do { index = (index+tankCount+dir)%tankCount; } while (index==GameLow && !pet.playing());
    }
    else if (ev == TDeckInput::kClick || ev == TDeckInput::kEnter) tankAction(pet.s.enabled ? index : EnableTank);
    else if (pet.s.enabled && ev == '0' && animals::edition != 4) tankAction(ChooseAnimal);
    else if (pet.s.enabled && ev >= '1' && ev <= '9') tankAction(ev - '1');
  }

  void drawTank(Adafruit_GFX& g) {
    drawTabs(g);
    auto button = [&](int x, int y, int w, int id, const char* label) {
      bool selected = id == EnableTank || id == sel[kTank];
      g.fillRoundRect(x, y, w, 28, 5, selected ? kAccent : kSelected);
      drawText(g, kSmall, x + (w - textWidth(kSmall, label))/2, y+18, label, selected ? kBg : kText);
      addHit(x, y, w, 28, kHitTank, id);
    };
    if (!pet.s.enabled) {
      picker.close();
      drawText(g, kBold, 12, 78, "Aquarium", kAccent);
      drawText(g, kBody, 12, 104, "Raise a pet and visit other radios.", kText);
      button(12, 127, 160, EnableTank, "Enable Aquarium");
      return;
    }
    uint32_t nowMs = millis();
    deck_tank::scene(g, pet, nowMs/(pet.s.depth ? 40 : 150), tankFedAt ? nowMs-tankFedAt : UINT32_MAX);
    char line[64];
    snprintf(line, sizeof line, "%s  %lum  Gen %lu", pet.life(), (unsigned long)pet.s.age,
             (unsigned long)pet.s.generation);
    drawClipped(g, kSmall, 6, 36, line, 153, kText);
    const char* status = pet.phase == pet.Home && pet.sleeping ? "Sleeping" : pet.result;
    if (pet.adoption == pet.Idle && pet.species() && pet.phase == pet.Home && !pet.sleeping) status = animals::lookup(pet.species()).name;
    drawClipped(g, kSmall, 164, 36, status, 150, kAccent);
    if (pet.visitor == pet.Present) {
      drawText(g, kSmall, 42, 85, "Guest", kText);
      drawClipped(g, kSmall, 82, 85, pet.guest, 190, kText);
    }
    snprintf(line, sizeof line, "Food %u%%  Joy %u%%  Dirt %u", pet.s.food, pet.s.happy, pet.s.dirt);
    drawText(g, kSmall, 5, 139, line, kText);
    drawText(g, kSmall, 184, 139, "To", kMuted);
    drawClipped(g, kSmall, 203, 139, settingValue(kPetPeer), 112, kAccent);
    const char* labels[] = {"Feed", "Clean", "Change colour", "Next contact",
                            pet.phase == pet.Home ? "Visit" : "Recall",
                            pet.s.hosting ? "Close hosting" : "Allow visitors",
                            "Return guest", "Breed",
                            hatchArmed && nowMs-hatchArmed < 8000 ? "Confirm retirement" : "Retire and hatch",
                            "Markings", "Eyes", "Surprise colours", pet.s.depth ? "Pixel view" : "Depth view",
                            pet.playing() ? "Higher" : "Guess game", pet.playing() ? "Lower" : "Guess game",
                            pet.adoption == pet.Idle ? "Adopt egg" : "Cancel adoption", "Choose animal"};
    const int index = sel[kTank];
    if (picker.active()) snprintf(line,sizeof line,"%s",picker.label());
    else snprintf(line, sizeof line, "%d / %d    %s", index+1, tankCount, labels[index]);
    button(4, 153, 54, PrevAction, "<");
    button(64, 153, 192, index, line);
    button(262, 153, 54, NextAction, ">");
    const char* detail = index < Markings ? settingValue(tankRow(index)) :
        index == Markings ? pet.pigmentName(pet.s.traits.scales) :
        index == Eyes ? pet.pigmentName(pet.s.traits.eyes) :
        index == Surprise ? "Randomise all three colours" :
        index == TankDepth ? "Switch water rendering" :
        index == GameHigh || index == GameLow ? pet.score() :
        index == AdoptEgg ? (pet.adoption == pet.Idle ? "Use selected egg companion" : pet.result) : !picker.active() ?
        animals::lookup(pet.species()).name : picker.group < 0 ? "Choose habitat" : "Choose animal";
    drawClipped(g, kBody, 10, 204, detail, W-20, kText);
    drawText(g, kSmall, 10, 229, "Roll to browse   Click to use   Keys 1-9", kMuted);
  }

  void handleTab(int ev) {
    const int count = screen == kDevice ? deviceActions() : visible_count;
    int& s = sel[tab];
    if (ev == TDeckInput::kLeft) {
      switchTab(-1);
    } else if (ev == TDeckInput::kRight) {
      switchTab(1);
    } else if (ev == TDeckInput::kUp) {
      if (s > 0) s--;
      if (screen != kDevice) clampSelection(count);
      rememberSelectedConv();
    } else if (ev == TDeckInput::kDown) {
      if (s < count - 1) s++;
      if (screen != kDevice) clampSelection(count);
      rememberSelectedConv();
    } else if (ev == TDeckInput::kClick || ev == TDeckInput::kEnter) {
      if (screen == kChats && s < visible_count) {
        rememberSelectedConv();
        openConv(convs[visible[s]]);
      } else if (screen == kContacts && s < visible_count) {
        const ContactRow& r = contacts[visible[s]];
        if (r.type != ADV_TYPE_CHAT && r.type != ADV_TYPE_ROOM) {
          showToast(r.type == ADV_TYPE_REPEATER ? "Repeaters can't be messaged" : "Sensors can't be messaged", kMuted,
                    2500);
          return;
        }
        Conv c;
        memset(&c, 0, sizeof(c));
        c.kind = r.type == ADV_TYPE_ROOM ? kRoom : kDm;
        memcpy(c.key, r.key, PUB_KEY_SIZE);
        memcpy(c.name, r.name, sizeof(c.name));
        openConv(c);
      } else if (screen == kDevice) {
        if (s == 0) sendAdvert(false);
        else if (s == 1) sendAdvert(true);
        else if (s == 2) startPrompt(kWifiName);
        else if (s == 3) startPrompt(kCommand);
        else if (s == 4) openSettings();
#if defined(FARSCAPE_MQTT_BRIDGE)
        else if (s == kDeviceActions && mqttRowShown()) toggleMqttPage();
#endif
      }
    } else if (screen != kDevice && ev == TDeckInput::kBackspace) {
      const size_t n = strlen(filter);
      if (n > 0) filter[n - 1] = 0;
      sel[tab] = top[tab] = 0;
#if defined(FARSCAPE_MQTT_BRIDGE)
    } else if (screen == kDevice && ev >= 0x20 && ev < 0x7F) {
      noteDeviceKey((char)ev);
#endif
    } else if (screen != kDevice && ev >= 0x20 && ev < 0x7F) {
      const size_t n = strlen(filter);
      if (n + 1 < sizeof(filter)) {
        filter[n] = (char)ev;
        filter[n + 1] = 0;
      }
      sel[tab] = top[tab] = 0;
      has_sel_conv = false;
    }
  }

  void handleConvo(int ev) {
    if (ev == TDeckInput::kLeft || (ev == TDeckInput::kBackspace && draft_len == 0)) {
      screen = tab;
      if (tab == kContacts) buildContacts();
    } else if (ev == TDeckInput::kBackspace) {
      draft[--draft_len] = 0;
    } else if (ev == TDeckInput::kEnter || ev == TDeckInput::kClick) {
      send();
    } else if (ev == TDeckInput::kUp) {
      scroll += scroll_step;  // limited when drawn
    } else if (ev == TDeckInput::kDown) {
      scroll = scroll > scroll_step ? scroll - scroll_step : 0;
    } else if (ev == TDeckInput::kRight) {
      scroll = 0;
    } else if (ev >= 0x20 && ev < 0x7F) {
      if (draft_len < draftLimit()) {
        draft[draft_len++] = (char)ev;
        draft[draft_len] = 0;
        scroll = 0;
      } else {
        showToast("That's as long as one message can be", kWarn, 1500);
      }
    }
  }

  void handlePrompt(int ev) {
    if (ev == TDeckInput::kLeft || (ev == TDeckInput::kBackspace && prompt_len == 0)) {
      screen = prompt_from;
    } else if (ev == TDeckInput::kBackspace) {
      prompt[--prompt_len] = 0;
    } else if (ev == TDeckInput::kEnter || ev == TDeckInput::kClick) {
      finishPrompt();
    } else if (ev >= 0x20 && ev < 0x7F && prompt_len + 1 < (int)sizeof(prompt)) {
      prompt[prompt_len++] = (char)ev;
      prompt[prompt_len] = 0;
    }
  }

  // ---------- quick settings

  void openQuick() {
    quick = true;
    quick_sel = 0;
  }

  // dir: -1 or +1; `buttons`: from the - and + buttons or rolling sideways (stops at the ends) rather than a click
  // (goes round).
  void quickChange(int row, int dir, bool buttons) {
    quick_sel = row;
    switch (row) {
      case kQuickBright:
        opt.bright = buttons ? clampStep(opt.bright, dir, kBrightSteps) : (uint8_t)((opt.bright + 1) % kBrightSteps);
        break;
      case kQuickKeys:
        opt.keys = buttons ? clampStep(opt.keys, dir, kKeyLightCount) : (uint8_t)((opt.keys + 1) % kKeyLightCount);
        break;
      case kQuickTank:
        quick = false;
        goTab(kTank);
        return;
      case kQuickOff:
        quick = false;
        sleepScreen();
        return;
      case kQuickSettings:
        quick = false;
        settings_sel = kSetBright;
        showSettingSel();
        screen = kSettings;
        return;
      default: return;
    }
    applyOptions();
    saveSettings();
  }

  void handleQuick(int ev) {
    if (ev == TDeckInput::kUp) {
      if (quick_sel > 0) quick_sel--;
    } else if (ev == TDeckInput::kDown) {
      if (quick_sel < kQuickRows - 1) quick_sel++;
    } else if (ev == TDeckInput::kLeft || ev == TDeckInput::kRight || ev == '-' || ev == '+' || ev == '=') {
      const int dir = ev == TDeckInput::kRight || ev == '+' || ev == '=' ? 1 : -1;
      if (quick_sel <= kQuickKeys) quickChange(quick_sel, dir, true);
      else if (ev == TDeckInput::kLeft) quick = false;
    } else if (ev == TDeckInput::kClick || ev == TDeckInput::kEnter) {
      quickChange(quick_sel, 1, false);
    } else if (ev == TDeckInput::kBackspace) {
      quick = false;
    }
  }

  void drawQuick(Adafruit_GFX& g) {
    addHit(0, 0, W, H, kHitQuickClose, 0);
    const int w = 300, x = (W - w) / 2;
    const int h = 26 + kQuickRows * kQuickRowH + 6;
    const int y = (H - h) / 2;
    g.fillRoundRect(x, y, w, h, 6, kBar);
    g.drawRoundRect(x, y, w, h, 6, kSelected);
    addHit(x, y, w, h, kHitBlock, 0);
    drawText(g, kBold, x + 10, y + 17, "Quick settings", kText);
    drawRight(g, kSmall, x + w - 10, y + 16, "hold: close", kMuted);
    char v[16];
    for (int i = 0; i < kQuickRows; i++) {
      const int ry = y + 26 + i * kQuickRowH;
      if (i == quick_sel) g.fillRoundRect(x + 4, ry, w - 8, kQuickRowH - 2, 4, kSelected);
      const char* label = i == kQuickBright ? "Brightness" : i == kQuickKeys ? "Keyboard light"
                          : i == kQuickTank ? "Aquarium" : i == kQuickOff  ? "Turn the screen off" : "More settings";
      drawText(g, kBody, x + 12, ry + 19, label, kText);
      if (i <= kQuickKeys) {
        if (i == kQuickBright) {
          snprintf(v, sizeof(v), "%d%%", brightLevel(opt.bright) * 100 / TDeckDisplay::kBrightnessLevels);
        } else {
          snprintf(v, sizeof(v), "%s", kKeyLightNames[opt.keys]);
        }
        const int bx = x + w - 10 - 26;
        drawButton(g, bx, ry + 3, 26, 22, "+", 0);
        drawButton(g, bx - 4 - 26 - 52, ry + 3, 26, 22, "-", 0);
        // the buttons' hits: row*2 for -, row*2+1 for +
        n_hits -= 2;
        addHit(bx - 4 - 26 - 52, ry, 26 + 4, kQuickRowH, kHitQuick, i * 2);
        addHit(bx - 4, ry, 30 + 4, kQuickRowH, kHitQuick, i * 2 + 1);
        const int vx = bx - 4 - 52 + (52 - textWidth(kSmall, v)) / 2;
        drawText(g, kSmall, vx, ry + 18, v, kAccent);
      } else {
        addHit(x + 4, ry, w - 8, kQuickRowH, kHitQuick, i * 2 + 1);
      }
    }
  }

  // ---------- drawing

  uint32_t now() const { return mesh->getRTCClock()->getCurrentTime(); }

  // The battery, clock and Wi-Fi on the right of the header. Returns where they start.
  int drawStatus(Adafruit_GFX& g) {
    const int left = drawStatusItems(g);
    addHit(left, 0, W - left, kHeaderH, kHitButton, kBtnQuick);
    return left;
  }

  int drawStatusItems(Adafruit_GFX& g) {
    char s[32];
    int x = W - 4;
    if (battery_mv > 1000) {
      // A battery, filled as far as it's charged.
      int pct = ((int)battery_mv - 3300) * 100 / (4150 - 3300);
      pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
      const uint16_t c = pct <= 15 ? kError : kMuted;
      g.drawRect(x - 17, 6, 16, 9, c);
      g.fillRect(x - 1, 8, 2, 5, c);
      const int fill = (pct * 12 + 50) / 100;
      if (fill > 0) g.fillRect(x - 15, 8, fill, 5, pct <= 15 ? kError : kGood);
      x -= 17 + 6;
    }
    const uint32_t t = now();
    if (t >= kMinSaneEpoch) {
      const localtime_ui::Civil c = localtime_ui::civil(t, mesh->farscape.tzMinutes());
      formatHM(c.hour, c.minute, s, sizeof(s));
      drawRight(g, kSmall, x, 14, s, kText);
      x -= textWidth(kSmall, s) + 8;
    }
    NetworkService& net = mesh->farscape.network();
    if (net.isWifiConnected()) {
      for (int i = 0; i < 3; i++) g.fillRect(x - 10 + i * 4, 14 - 4 - i * 3, 3, 4 + i * 3, kGood);  // signal bars
      return x - 10 - 6;
    } else if (net.isSetupApActive()) {
      drawRight(g, kSmall, x, 14, "AP", kWarn);
      x -= textWidth(kSmall, "AP") + 4;
    } else {
      return x;
    }
    return x - 12;
  }

  void drawTabs(Adafruit_GFX& g) {
    g.fillRect(0, 0, W, kHeaderH, kBar);
    // The open tab in bold, the others small.
    static const char* const kNames[kTabs] = {"Tank", "Chats", "Contacts", "Device"};
    const int right = drawStatus(g);
    // Space the tabs out as far as the status on the right allows.
    const int unread = totalUnread();
    char badge[8] = "";
    if (unread > 0) snprintf(badge, sizeof(badge), unread > 99 ? "99+" : "%d", unread);
    int used = 0;
    for (int i = 0; i < kTabs; i++) used += textWidth(i == (int)tab ? kBold : kSmall, kNames[i]);
    if (badge[0] != 0) used += textWidth(kSmall, badge) + 9;
    // The 12-hour clock, AP indicator and a 99+ badge can all be present.
    bool compact = used + 4 + 2*kTabs > right;
    if (compact) used -= textWidth(kBold, kNames[tab]) - textWidth(kSmall, kNames[tab]);
    int gap = (right - 4 - used) / kTabs;
    gap = gap > 10 ? 10 : gap < 2 ? 2 : gap;
    int x = 4;
    for (int i = 0; i < kTabs; i++) {
      const bool active = i == (int)tab;
      const Font* f = active && !compact ? kBold : kSmall;
      const int w = textWidth(f, kNames[i]);
      drawText(g, f, x, active && !compact ? 16 : 14, kNames[i], active ? kText : kMuted);
      if (active) g.fillRect(x, kHeaderH - 3, w, 3, kAccent);
      const int tab_x = x;
      x += w;
      if (i == kChats && badge[0] != 0) {
        const int bw = textWidth(kSmall, badge) + 6;
        g.fillRoundRect(x + 3, 5, bw, 13, 6, kAccent);
        drawText(g, kSmall, x + 6, 15, badge, kBg);
        x += bw + 3;
      }
      addHit(tab_x - gap / 2, 0, x - tab_x + gap, kHeaderH, kHitTab, i);
      x += gap;
    }
  }

  void drawFooter(Adafruit_GFX& g, const char* hint) {
    g.fillRect(0, H - kFooterH, W, kFooterH, kBar);
    if (filter[0] != 0 && screen != kDevice) {
      char s[48];
      snprintf(s, sizeof(s), "Search: %s_", filter);
      drawText(g, kSmall, 6, H - 2, s, kAccent);
      drawRight(g, kSmall, W - 6, H - 2, "Backspace: clear", kMuted);
    } else {
      drawText(g, kSmall, 6, H - 2, hint, kMuted);
    }
  }

  void drawEmpty(Adafruit_GFX& g, const char* line1, const char* line2) {
    drawCentered(g, kBody, 110, line1, kText);
    if (line2 != nullptr) drawCentered(g, kSmall, 132, line2, kMuted);
  }

  void drawChats(Adafruit_GFX& g) {
    buildChats();
    filterList();
    if (visible_count == 0) {
      drawEmpty(g, filter[0] ? "No chats match" : "No chats yet", filter[0] ? nullptr : "Add channels from the web page");
    }
    const uint32_t t = now();
    const int tz = mesh->farscape.tzMinutes();
    for (int r = 0; r < list_rows && top[kChats] + r < visible_count; r++) {
      const int vi = top[kChats] + r;
      const Conv& c = convs[visible[vi]];
      const int y = kHeaderH + r * row_h;
      if (vi == sel[kChats]) g.fillRect(0, y, W, row_h, kSelected);
      addHit(0, y, W, row_h, kHitRow, vi);
      char when[16];
      formatTime(c.last_ts, t, tz, false, when, sizeof(when));
      if (c.last_seq == 0) when[0] = 0;
      const int tb = y + 3 + title.ascent;  // the name's baseline
      const int pb = tb + body.line - 1;     // the last message's
      const int when_w = textWidth(meta.font, when);
      const int room_w = c.kind == kRoom ? textWidth(meta.font, "room") + 12 : 0;
      int x = drawClipped(g, title.font, 8, tb, c.name, W - 24 - when_w - room_w, kText);
      if (c.kind == kRoom) drawText(g, meta.font, x + 6, tb - 1, "room", kMuted);
      drawRight(g, meta.font, W - 8, tb - 2, when, kMuted);
      int badge_w = 0;
      if (c.unread > 0) {
        char n[8];
        snprintf(n, sizeof(n), c.unread > 99 ? "99+" : "%u", (unsigned)c.unread);
        badge_w = textWidth(kSmall, n) + 10;
        g.fillRoundRect(W - 8 - badge_w, pb - 11, badge_w, 13, 6, kAccent);
        drawText(g, kSmall, W - 3 - badge_w, pb - 1, n, kBg);
        badge_w += 6;
      }
      drawClipped(g, body.font, 8, pb, c.last_seq != 0 ? c.preview : "No messages yet", W - 16 - badge_w,
                  c.unread > 0 ? kText : kMuted);
      g.drawFastHLine(8, y + row_h - 1, W - 16, kBar);
    }
    drawTabs(g);
    drawFooter(g, "Tap or click to open  < >: tabs  Type: search");
  }

  void drawContacts(Adafruit_GFX& g) {
    if (millis() - contacts_built > 5000 || contacts_total != mesh->getNumContacts() ||
        contacts_rev != mesh->farscape.contactsRev()) {
      buildContacts();
    }
    filterList();
    if (visible_count == 0) {
      if (filter[0] != 0) drawEmpty(g, "No contacts match", nullptr);
      else drawEmpty(g, "No contacts yet", "Send an advert from Device so others can find you");
    }
    const uint32_t t = now();
    for (int r = 0; r < list_rows && top[kContacts] + r < visible_count; r++) {
      const int vi = top[kContacts] + r;
      const ContactRow& c = contacts[visible[vi]];
      const int y = kHeaderH + r * row_h;
      if (vi == sel[kContacts]) g.fillRect(0, y, W, row_h, kSelected);
      addHit(0, y, W, row_h, kHitRow, vi);
      const int tb = y + 3 + title.ascent;
      int nx = 8;
      if (c.fav) nx = drawText(g, title.font, nx, tb, "*", kWarn) + 4;  // the fonts have no star
      drawClipped(g, title.font, nx, tb, c.name, W - 8 - nx, kText);
      char line[64];
      char heard[24] = "";
      if (c.heard >= kMinSaneEpoch && t >= c.heard) {
        const uint32_t ago = t - c.heard;
        if (ago < 3600) snprintf(heard, sizeof(heard), ", heard %lum ago", (unsigned long)(ago / 60));
        else if (ago < 86400) snprintf(heard, sizeof(heard), ", heard %luh ago", (unsigned long)(ago / 3600));
        else snprintf(heard, sizeof(heard), ", heard %lud ago", (unsigned long)(ago / 86400));
      }
      const char* kind = c.type == ADV_TYPE_ROOM ? "Room server" : c.type == ADV_TYPE_REPEATER ? "Repeater"
                         : c.type == ADV_TYPE_SENSOR ? "Sensor" : "Companion";
      snprintf(line, sizeof(line), "%s, %s%s", kind, c.routed ? "direct route" : "flood", heard);
      drawClipped(g, meta.font, 8, tb + meta.line + 4, line, W - 16, kMuted);
      g.drawFastHLine(8, y + row_h - 1, W - 16, kBar);
    }
    drawTabs(g);
    drawFooter(g, "Tap or click to message  < >: tabs  Type: search");
  }

  void drawInfo(Adafruit_GFX& g, int y, const char* label, const char* value, uint16_t color) {
    drawText(g, kSmall, 8, y, label, kMuted);
    char v[64];
    screenText(value, v, sizeof(v));
    drawClipped(g, kSmall, 74, y, v, W - 82, color);
  }

  void drawDevice(Adafruit_GFX& g) {
    NetworkService& net = mesh->farscape.network();
    NodePrefs* prefs = mesh->getNodePrefs();
    char s[96];
    int y = kHeaderH + 12;
    drawInfo(g, y, "Name", prefs->node_name, kText);
    y += 12;
    if (net.isWifiConnected()) {
      snprintf(s, sizeof(s), "http://%s/", WiFi.localIP().toString().c_str());
      drawInfo(g, y, "Web page", s, kAccent);
    } else if (net.isSetupApActive()) {
      snprintf(s, sizeof(s), "join %s, open http://192.168.4.1/", net.getSetupApSsid());
      drawInfo(g, y, "Web page", s, kWarn);
    } else {
      drawInfo(g, y, "Web page", "waiting for Wi-Fi", kMuted);
    }
    y += 12;
    if (net.getWifiSSID()[0] == 0) snprintf(s, sizeof(s), "not set up");
    else snprintf(s, sizeof(s), "%s, %s", net.getWifiSSID(), net.isWifiConnected() ? "connected" : "connecting");
    drawInfo(g, y, "Wi-Fi", s, net.isWifiConnected() ? kText : kMuted);
    y += 12;
    snprintf(s, sizeof(s), "%.3f MHz SF%u BW%g CR%u %d dBm", prefs->freq, (unsigned)prefs->sf, prefs->bw,
             (unsigned)prefs->cr, (int)prefs->tx_power_dbm);
    drawInfo(g, y, "Radio", s, kText);
    y += 12;
    snprintf(s, sizeof(s), "%.2f V, %d contacts, %d messages", battery_mv / 1000.0f, mesh->getNumContacts(),
             mesh->farscape.historyCount());
    drawInfo(g, y, "Status", s, kText);
    y += 12;

    static const char* const kActions[kDeviceActions + 1] = {"Send advert (nearby)", "Send advert (whole mesh)",
                                                             "Wi-Fi network", "Run a command", "Settings",
                                                             "MQTT bridge page"};
    const int rows = deviceActions(), row_h = deviceRowH();
    if (sel[kDevice] >= rows) sel[kDevice] = rows - 1;
    const int top_y = H - kFooterH - rows * row_h;
    for (int i = 0; i < rows; i++) {
      const int ry = top_y + i * row_h;
      if (i == sel[kDevice]) g.fillRect(0, ry, W, row_h, kSelected);
      addHit(0, ry, W, row_h, kHitRow, i);
      drawText(g, kBody, 12, ry + row_h - 6, kActions[i], kText);
#if defined(FARSCAPE_MQTT_BRIDGE)
      if (i == kDeviceActions) {
        const bool on = mesh->farscape.isMqttPageOn();
        const char* v = !on ? "Hidden" : !mesh->bridge.config().enabled ? "On, bridge off"
                        : mesh->bridge.isConnected() ? "On, connected" : "On, not connected";
        drawRight(g, kSmall, W - 10, ry + row_h - 8, v, on ? kAccent : kMuted);
      }
#endif
      if (i == 2) {
        screenText(net.getWifiSSID()[0] ? net.getWifiSSID() : "not set", s, sizeof(s));
        char clipped[24];
        StrHelper::strncpy(clipped, s, sizeof(clipped));
        drawRight(g, kSmall, W - 10, ry + row_h - 8, clipped, kMuted);
      }
    }
    drawTabs(g);
    // What input the device found, to tell a missing part from a fault in the screen.
    char hint[64];
    snprintf(hint, sizeof(hint), "Touch: %s   Keyboard: %s", touch.found() ? "ready" : "not found",
             input.hasKeyboard() ? "ready" : "not heard yet");
    drawFooter(g, hint);
  }

  // Lays out one message into text/lines. Returns its bubble's size.
  void layoutMessage(const FarscapeMsg* m, int* n_lines, int* w, int* h, char* meta_text, size_t meta_cap,
                     int* meta_split, uint16_t* status_color) {
    screenText(m->text, text, sizeof(text));
    int n = textlayout::wrap(text, bubble_w - 2 * kPadX, charWidth, (void*)body.font, lines, kMaxLines);
    if (n == 0) {
      lines[0].start = 0;
      lines[0].len = 0;
      n = 1;
    }
    int text_w = 0;
    for (int i = 0; i < n; i++) {
      const int lw = textWidth(body.font, &text[lines[i].start], lines[i].len);
      if (lw > text_w) text_w = lw;
    }
    // Meta line: [author  ]time[  status]; meta_split marks where the author ends.
    char author[40] = "";
    if (!m->out && open.kind != kDm && m->name[0] != 0) {
      screenText(m->name, author, sizeof(author));
      const size_t al = strlen(author);
      if (al + 2 < sizeof(author)) memcpy(&author[al], "  ", 3);
    }
    char when[24];
    formatTime(m->ts, now(), mesh->farscape.tzMinutes(), true, when, sizeof(when));
    const char* status = "";
    *status_color = kMuted;
    if (m->out) {
      switch (m->status) {
        case FarscapeMsg::PENDING: status = "  sending"; break;
        case FarscapeMsg::DELIVERED: status = "  delivered"; *status_color = kGood; break;
        case FarscapeMsg::UNCONFIRMED: status = "  not confirmed"; *status_color = kWarn; break;
        case FarscapeMsg::FAILED: status = "  failed"; *status_color = kError; break;
        default: status = m->kind == FarscapeMsg::CHANNEL ? "  sent" : ""; break;
      }
    }
    *meta_split = strlen(author);
    snprintf(meta_text, meta_cap, "%s%s%s", author, when, status);
    const int meta_w = textWidth(meta.font, meta_text);
    *n_lines = n;
    *w = (text_w > meta_w ? text_w : meta_w) + 2 * kPadX;
    if (*w > bubble_w) *w = bubble_w;
    *h = kPadY + meta.line + n * body.line + kPadY;
  }

  void drawMessages(Adafruit_GFX& g, int area_top, int area_bottom) {
    FarscapeWeb& web = mesh->farscape;
    int count = 0;
    uint32_t newest = 0;
    for (int i = 0; i < web.historyCount(); i++) {
      const FarscapeMsg* m = web.historyAt(i);
      if (!inConv(open, m)) continue;
      msg_idx[count++] = i;
      newest = m->seq;
    }
    if (newest != 0) markRead(open, newest);
    if (count == 0) {
      drawCentered(g, body.font, (area_top + area_bottom) / 2, "No messages yet", kMuted);
      drawCentered(g, kSmall, (area_top + area_bottom) / 2 + 18, "Type below and press Enter to send", kMuted);
      return;
    }
    for (int pass = 0; pass < 2; pass++) {
      int y = area_bottom - kGap + scroll;  // bottom of the next bubble up
      bool reached_oldest = true;
      for (int k = count - 1; k >= 0; k--) {
        if (y < area_top) {
          reached_oldest = false;
          break;
        }
        const FarscapeMsg* m = web.historyAt(msg_idx[k]);
        int n, w, h, split;
        uint16_t status_color;
        char meta_text[96];
        layoutMessage(m, &n, &w, &h, meta_text, sizeof(meta_text), &split, &status_color);
        y -= h;
        if (pass == 1 && y < area_bottom && y + h > area_top) {
          const int x = m->out ? W - 6 - w : 6;
          g.fillRoundRect(x, y, w, h, 6, m->out ? kMine : kTheirs);
          int mx = x + kPadX;
          const int my = y + kPadY + 1 + meta.ascent;
          mx = drawText(g, meta.font, mx, my, meta_text, kAccent, split);
          const char* rest = meta_text + split;
          const char* status = strstr(rest, "  ");
          const size_t when_len = status != nullptr ? (size_t)(status - rest) : strlen(rest);
          mx = drawText(g, meta.font, mx, my, rest, m->out ? rgb(190, 205, 230) : kMuted, when_len);
          if (status != nullptr) drawText(g, meta.font, mx, my, status, status_color);
          for (int i = 0; i < n; i++) {
            drawText(g, body.font, x + kPadX, y + kPadY + meta.line + i * body.line + body.ascent, &text[lines[i].start], kText,
                     lines[i].len);
          }
        }
        y -= kGap;
      }
      if (pass == 0) {
        // Scrolled past the oldest message: pull back so it sits at the top.
        if (reached_oldest && y + kGap > area_top && scroll > 0) {
          scroll -= (y + kGap) - area_top;
          if (scroll < 0) scroll = 0;
        }
      }
    }
    if (scroll > 0) {
      g.fillRoundRect(W - 62, area_bottom - 16, 56, 13, 6, kAccent);
      drawText(g, kSmall, W - 58, area_bottom - 6, "> latest", kBg);
      addHit(W - 62, area_bottom - 16, 56, 13, kHitButton, kBtnLatest);
    }
  }

  void drawConvo(Adafruit_GFX& g) {
    // The message box: as many lines as the draft needs, up to kDraftLines.
    const int counter_w = 26 + 50;  // the bytes left, and Send
    const int box_text_w = W - 2 * 8 - counter_w;
    textlayout::Line draft_lines[16];
    int n = textlayout::wrap(draft, box_text_w, charWidth, (void*)body.font, draft_lines, 16);
    // A trailing space or line break still needs room for the cursor.
    const int shown = n < 1 ? 1 : n > kDraftLines ? kDraftLines : n;
    const int box_h = shown * body.line + 8;
    const int box_top = H - box_h;

    drawMessages(g, kHeaderH, box_top);

    // Header
    g.fillRect(0, 0, W, kHeaderH, kBar);
    int x = drawText(g, kBold, 6, 16, "<", kMuted);
    const char* kind = open.kind == kChannel ? "channel" : open.kind == kRoom ? "room" : "direct";
    x = drawClipped(g, kBold, x + 6, 16, open.name, W - 150, kText);
    drawText(g, kSmall, x + 6, 15, kind, kMuted);
    drawStatus(g);
    addHit(0, 0, 150, kHeaderH, kHitButton, kBtnBack);

    // Message box
    g.fillRect(0, box_top, W, box_h, kBar);
    g.drawFastHLine(0, box_top, W, kSelected);
    if (draft_len == 0) {
      drawText(g, body.font, 8, box_top + 4 + body.ascent, "Message", kMuted);
      g.fillRect(8, box_top + 6, 2, body.line - 4, kAccent);
    } else {
      const int first = n > kDraftLines ? n - kDraftLines : 0;
      int cx = 8, cy = box_top + 4;
      for (int i = first; i < n; i++) {
        const int ly = box_top + 4 + (i - first) * body.line;
        cx = drawText(g, body.font, 8, ly + body.ascent, &draft[draft_lines[i].start], kText, draft_lines[i].len);
        cy = ly;
      }
      // Spaces at the end aren't drawn, but the cursor goes after them.
      for (int i = draft_len - 1; i >= 0 && draft[i] == ' '; i--) cx += charWidth((void*)body.font, ' ');
      if (cx > W - 8 - counter_w) cx = W - 8 - counter_w;
      g.fillRect(cx + 1, cy + 2, 2, body.line - 4, kAccent);
    }
    char left[8];
    const int remaining = draftLimit() - draft_len;
    snprintf(left, sizeof(left), "%d", remaining);
    drawRight(g, kSmall, W - 56, box_top + 14, left, remaining < 10 ? kWarn : kMuted);
    if (draft_len > 0) drawButton(g, W - 50, box_top + 3, 44, 19, "Send", kBtnSend, true);
  }

  void drawPrompt(Adafruit_GFX& g) {
    g.fillRect(0, 0, W, kHeaderH, kBar);
    const char* title = prompt_for == kWifiName       ? "Wi-Fi network"
                        : prompt_for == kWifiPassword ? "Wi-Fi password"
                        : prompt_for == kTimeZone     ? "Time zone"
                        : prompt_for == kDateTime     ? "Date and time"
                                                      : "Run a command";
    drawText(g, kBold, 8, 16, title, kText);
    drawStatus(g);
    int y = kHeaderH + 24;
    if (prompt_for == kWifiName) {
      drawText(g, kSmall, 8, y, "The name of the network to join. Leave it empty", kMuted);
      drawText(g, kSmall, 8, y + 11, "to forget the saved network.", kMuted);
    } else if (prompt_for == kWifiPassword) {
      char s[64], line[112];
      screenText(wifi_name, s, sizeof(s));
      snprintf(line, sizeof(line), "Password for %s (empty for an open network).", s);
      drawClipped(g, kSmall, 8, y, line, W - 16, kMuted);
    } else if (prompt_for == kTimeZone) {
      drawText(g, kSmall, 8, y, "Hours from UTC, like +10, -5 or +5:30. The web", kMuted);
      drawText(g, kSmall, 8, y + 11, "page uses it too.", kMuted);
    } else if (prompt_for == kDateTime) {
      drawText(g, kSmall, 8, y, "Local date and time, like 2026-12-14 09:30. With", kMuted);
      drawText(g, kSmall, 8, y + 11, "Wi-Fi the clock is set from the network instead.", kMuted);
    } else {
      drawText(g, kSmall, 8, y, "A command for the device, as on the web page's", kMuted);
      drawText(g, kSmall, 8, y + 11, "console: for example  get wifi.status  or  reboot", kMuted);
    }
    const int box_y = kHeaderH + 60;
    g.fillRoundRect(6, box_y, W - 12, kLineH + 10, 4, kBar);
    g.drawRoundRect(6, box_y, W - 12, kLineH + 10, 4, kAccent);
    // Show the end of what was typed when it's wider than the box.
    const char* shown = prompt;
    while (textWidth(kBody, shown) > W - 30 && *shown != 0) shown++;
    const int cx = drawText(g, kBody, 12, box_y + 5 + kAscent, shown, kText);
    g.fillRect(cx + 1, box_y + 7, 2, kLineH - 4, kAccent);
    drawButton(g, W - 6 - 80, box_y + kLineH + 20, 80, 24, "OK", kBtnOk, true);
    drawButton(g, W - 6 - 80 - 8 - 80, box_y + kLineH + 20, 80, 24, "Cancel", kBtnCancel);
    drawText(g, kSmall, 8, H - 2, "Enter: OK   Backspace on empty, or <: cancel", kMuted);
  }

  void drawCalibration(Adafruit_GFX& g) {
    g.fillRect(0, 0, W, kHeaderH, kBar);
    drawText(g, kBold, 8, 16, "Calibrate the touch screen", kText);
    char line[48];
    snprintf(line, sizeof(line), "Tap the middle of the cross (%d of 3)", calib_step + 1);
    drawCentered(g, kSmall, 125, line, kText);
    drawCentered(g, kSmall, 140, "Roll the trackball left to cancel", kMuted);
    const int x = kCalX[calib_step], y = kCalY[calib_step];
    g.drawFastHLine(x - 10, y, 21, kAccent);
    g.drawFastVLine(x, y - 10, 21, kAccent);
    g.drawCircle(x, y, 5, kAccent);
  }

  void drawToast(Adafruit_GFX& g) {
    if (toast[0] == 0) return;
    textlayout::Line tl[4];
    const int n = textlayout::wrap(toast, W - 36, charWidth, (void*)kSmall, tl, 4);
    if (n == 0) return;
    const int h = n * kSmallH + 10;
    const int y = (screen == kConvo || screen == kTank ? kHeaderH + 6 : H - kFooterH - h - 6);
    g.fillRoundRect(10, y, W - 20, h, 6, kBar);
    g.drawRoundRect(10, y, W - 20, h, 6, toast_color);
    for (int i = 0; i < n; i++) {
      drawText(g, kSmall, 18, y + 5 + 8 + i * kSmallH, &toast[tl[i].start], toast_color, tl[i].len);
    }
    addHit(10, y, W - 20, h, kHitToast, 0);  // tap to dismiss
  }

  void render() {
    Adafruit_GFX& g = display->gfx();
    g_frame = display->frameBuffer();
    n_hits = 0;
    g.fillScreen(kBg);
    g.setTextWrap(false);
    switch (screen) {
      case kChats: drawChats(g); break;
      case kContacts: drawContacts(g); break;
      case kTank: drawTank(g); break;
      case kDevice: drawDevice(g); break;
      case kConvo: drawConvo(g); break;
      case kPrompt: drawPrompt(g); break;
      case kCalib: drawCalibration(g); break;
      case kSettings: drawSettings(g); break;
      case kPresets: drawPresets(g); break;
    }
    if (quick) drawQuick(g);
    drawToast(g);
    display->flush();
    last_render = millis();
    dirty = false;
  }

  // A summary of what the screen shows besides the current page, to redraw when it changes.
  uint32_t statusSignature() {
    NetworkService& net = mesh->farscape.network();
    const uint32_t t = now();
    uint32_t sig = t / 60;
    sig = sig * 31 + battery_mv / 50;
    sig = sig * 31 + (net.isWifiConnected() ? 1 : 0) + (net.isSetupApActive() ? 2 : 0);
    sig = sig * 31 + mesh->farscape.latestRev();
    sig = sig * 31 + mesh->farscape.configRev();  // channels or settings changed, here, on the web page or in an app
    sig = sig * 31 + mesh->farscape.contactsRev();
    sig = sig * 31 + mesh->farscape.readRev();    // read in a browser
    sig = sig * 31 + mesh->getNumContacts();
    sig = sig * 31 + (touch.found() ? 1 : 0) + (input.hasKeyboard() ? 2 : 0);
    return sig;
  }
};

UITask::UITask(mesh::MainBoard* board, DisplayDriver* display)
    : AbstractUITask(board), _display(static_cast<TDeckDisplay*>(display)), _s(nullptr) {}

void UITask::begin(DisplayDriver* display, SensorManager* sensors, NodePrefs* node_prefs,
                   MultiSerialInterface* serial, BaseChatMesh* mesh, uint32_t ble_pin, const char* ver,
                   const char* build_date) {
  (void)sensors;
  (void)node_prefs;
  (void)ble_pin;
  (void)ver;
  (void)build_date;
  _interfaceManager = serial;
  if (display != nullptr) _display = static_cast<TDeckDisplay*>(display);
  if (_display == nullptr) {
    TDeckBoot::mark("ERROR: UI display unavailable");
    return;
  }

  TDeckBoot::mark("UI allocation");
  void* mem = allocate(sizeof(State));
  if (mem == nullptr) {
    TDeckBoot::mark("ERROR: UI state allocation failed");
    return;
  }
  State* s = new (mem) State();
  s->mesh = static_cast<MyMesh*>(mesh);
  s->display = _display;
  s->board = _board;
  const int history = s->mesh->farscape.historyCapacity() > 0 ? s->mesh->farscape.historyCapacity() : 1;
  const int list_cap = MAX_CONTACTS > MAX_GROUP_CHANNELS + kMaxDirect ? MAX_CONTACTS : MAX_GROUP_CHANNELS + kMaxDirect;
  s->convs = static_cast<Conv*>(allocate(sizeof(Conv) * (MAX_GROUP_CHANNELS + kMaxDirect)));
  s->contacts = static_cast<ContactRow*>(allocate(sizeof(ContactRow) * MAX_CONTACTS));
  s->visible = static_cast<int16_t*>(allocate(sizeof(int16_t) * list_cap));
  s->msg_idx = static_cast<int16_t*>(allocate(sizeof(int16_t) * history));
  if (s->convs == nullptr || s->contacts == nullptr || s->visible == nullptr || s->msg_idx == nullptr) {
    TDeckBoot::mark("ERROR: UI buffers allocation failed");
    Adafruit_GFX& g = _display->gfx();
    g.fillScreen(kBg);
    drawCentered(g, kBody, 120, "Not enough memory for the screen", kError);
    _display->flush();
    return;
  }
  TDeckBoot::mark("keyboard and trackball init");
  s->input.begin(Wire);
  TDeckBoot::mark("GT911 probe");
  s->touch.begin(Wire);
  TDeckBoot::mark(s->touch.found() ? "GT911 detected" : "GT911 pending, will retry");
  s->loadCalibration();
  s->loadSettings();
  if (pet.s.enabled) s->screen = s->tab = kTank;
  node_prefs->ui_auto_off_delay = s->screenTimeoutMs()/1000;
  node_prefs->ui_font = s->opt.text;
  s->last_input = millis();
  s->battery_mv = _board->getBattMilliVolts();
  s->next_battery = millis() + 10000;
  _s = s;
  TDeckBoot::mark("UI settings loaded");
}

void UITask::onMessageRecv(mesh::Packet* pkt, const ContactInfo& from, uint8_t txt_type, uint32_t sender_timestamp,
                           const char* text) {
  (void)pkt;
  (void)txt_type;
  (void)sender_timestamp;
  if (_s == nullptr) return;
  State& s = *_s;
  const bool watching = s.awake() &&
 ((s.screen == kConvo && s.open.kind != kChannel &&
                          memcmp(s.open.key, from.id.pub_key, PUB_KEY_SIZE) == 0));
  if (!watching) {
    char msg[160];
    snprintf(msg, sizeof(msg), "%s: %s", from.name, text);
    if (s.opt.popups) s.showToast(s.mesh->getNodePrefs()->ui_private ? "New message" : msg, kAccent, 4000);
  }
  if (s.opt.wake && !s.mesh->getNodePrefs()->ui_private) s.wake();
  s.dirty = true;
}

void UITask::onChannelMessageRecv(mesh::Packet* pkt, ChannelDetails& channel_details, const char* text) {
  (void)pkt;
  if (_s == nullptr) return;
  State& s = *_s;
  char name[33];
  screenText(channel_details.name, name, sizeof(name));
  const bool watching = s.awake() &&
 ((s.screen == kConvo && s.open.kind == kChannel && strcmp(s.open.name, name) == 0));
  if (!watching) {
    char msg[200];
    snprintf(msg, sizeof(msg), "%s  %s", channel_details.name, text);
    if (s.opt.popups) s.showToast(s.mesh->getNodePrefs()->ui_private ? "New message" : msg, kAccent, 4000);
  }
  if (s.opt.wake && !s.mesh->getNodePrefs()->ui_private) s.wake();
  s.dirty = true;
}

void UITask::notify(UIEventType t) {
  (void)t;
  if (_s != nullptr) _s->dirty = true;
}

void UITask::settingsChanged() {
  if (!_s) return;
  auto p = _s->mesh->getNodePrefs();
  for (int i = 0; i < kTimeoutCount; ++i)
    if (kTimeouts[i]/1000 == p->ui_auto_off_delay) _s->opt.timeout = i;
  _s->opt.text = p->ui_font;
  _s->applyTextSize(p->ui_font);
  _s->saveSettings();
  _s->dirty = true;
}

void UITask::loop() {
  if (_s == nullptr) return;
  State& s = *_s;
  const unsigned long now_ms = millis();

  s.wake_delay.active(now_ms);  // expire even when no input arrives
  for (int ev = s.input.read(); ev != TDeckInput::kNone; ev = s.input.read()) {
    if (!s.awake()) {
      s.wake();
      s.wake_delay.start(millis(), kWakeIgnoreMs);
      continue;
    }
    s.last_input = millis();
    if (s.wake_delay.active(millis())) continue;
    s.handle(ev);
  }
  {
    TDeckTouch::Point raw[2];
    s.handleTouch(raw, s.opt.touch ? s.touch.read(raw, 2) : 0);
  }

  // Signed, and against the clock now: input read during this loop (the touch screen's I2C reads take a
  // moment) is later than now_ms, and an unsigned difference would wrap and turn the screen straight off.
  const NodePrefs* prefs = s.mesh->getNodePrefs();
  if (s.inverted != bool(prefs->ui_invert)) {
    s.inverted = prefs->ui_invert;
    _display->setInverted(s.inverted);
  }
  const unsigned long timeout = s.screenTimeoutMs();
  static bool night = false;
  if ((long)(now_ms - s.next_status) >= 0) {
    const uint32_t now = s.now();
    night = screen::night(now < kMinSaneEpoch ? -1 : localtime_ui::civil(now, s.mesh->farscape.tzMinutes()).hour,
                          prefs->ui_night_start, prefs->ui_night_end);
  }
  if (s.idle_off && !night && !prefs->ui_auto_off_blank) {
    s.idle_off = false;
    s.showClock();
    _display->setBacklight(true);
  }
  if (s.clock_visible || (timeout && s.awake() && (long)(millis() - s.last_input) > (long)timeout)) {
    if (night || prefs->ui_auto_off_blank) {
      s.idle_off = true;
      s.sleepScreen();
    }
    else s.showClock();
  }
  if (s.toast[0] != 0 && (long)(now_ms - s.toast_until) >= 0) {
    s.toast[0] = 0;
    s.dirty = true;
  }
  if ((long)(now_ms - s.next_battery) >= 0) {
    s.battery_mv = _board->getBattMilliVolts();
    s.next_battery = now_ms + 10000;
  }
  if ((long)(now_ms - s.next_status) >= 0) {
    s.next_status = now_ms + 1000;
    const uint32_t sig = s.statusSignature();
    if (sig != s.status_sig) {
      s.status_sig = sig;
      s.dirty = true;
    }
  }
  if (s.screen == kTank && !s.quick && s.awake()) {
    // Keep input-driven redraws immediate. Only pace the background animation.
    const bool resting = now_ms - s.last_input >= 30000 || (pet.sleeping && pet.visitor != pet.Present);
    const unsigned interval = !pet.s.enabled || resting ? 1000 : pet.s.depth && pet.species()<15 ? 80 : 150;
    if (now_ms - s.last_render >= interval) s.dirty = true;
  }
  if (s.dirty && s.awake() && millis() - s.last_render >= kFrameMs) {
    static bool firstFrame = true;
    if (firstFrame) TDeckBoot::mark("first UI render");
    s.render();
    if (firstFrame) {
      firstFrame = false;
      TDeckBoot::mark("first UI frame sent");
    }
  }
}

#endif
