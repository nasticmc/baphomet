// JSON API behind the Farscape web interface (FARSCAPE_WEB builds). Every function here
// runs on the main loop: FarscapeWeb hands web requests over from the server task.

#if defined(FARSCAPE_WEB)

#include "MyMesh.h"
#include "SurveyLog.h"

#include <WiFi.h>
#include <esp_ota_ops.h>
#include <helpers/web/Recovery.h>
#include <helpers/ui/ScreenLayout.h>
#include <helpers/ui/tdeck/RadioPresets.h>
#include <helpers/TxtDataHelpers.h>
#include <helpers/UTF8Helpers.h>

namespace {

constexpr uint32_t kMinSaneEpoch = 1735689600;  // 2025-01-01
#ifndef FARSCAPE_BRIDGE_BODY_SIZE
  #define FARSCAPE_BRIDGE_BODY_SIZE 640  // FARSCAPE_API_BODY_SIZE in WebPanelServer.cpp
#endif

// Contacts added or removed here are written to flash after this delay, as MyMesh does for the app's commands.
#ifndef LAZY_CONTACTS_WRITE_DELAY
  #define LAZY_CONTACTS_WRITE_DELAY 5000
#endif

// Companion protocol notices (MyMesh.cpp's PUSH_CODE_NEW_ADVERT and PUSH_CODE_CONTACT_DELETED), so a MeshCore app
// that is connected hears about contacts added or removed here, as it does when the radio adds or replaces one.
constexpr uint8_t kPushNewContact = 0x8A;
constexpr uint8_t kPushContactDeleted = 0x8F;
// The answers to CMD_APP_START and CMD_GET_CHANNEL, sent unasked when the settings or a channel change here.
constexpr uint8_t kRespSelfInfo = 5;
constexpr uint8_t kRespChannelInfo = 18;

// Appends JSON into a fixed buffer. Once something does not fit, `full` is set and
// nothing more is written; callers commit whole items with mark()/rewind().
class Json {
public:
  Json(char* buf, size_t cap) : _buf(buf), _cap(cap), _len(0), full(false) { if (cap) buf[0] = 0; }

  void raw(const char* s) { put(s, strlen(s)); }
  void chr(char c) { put(&c, 1); }
  void str(const char* s, size_t max_len = (size_t)-1) {
    chr('"');
    for (size_t i = 0; i < max_len && s[i] != 0; i++) {
      unsigned char c = static_cast<unsigned char>(s[i]);
      if (c == '"' || c == '\\') {
        char e[2] = {'\\', static_cast<char>(c)};
        put(e, 2);
      } else if (c < 0x20) {
        char e[8];
        snprintf(e, sizeof(e), "\\u%04x", c);
        raw(e);
      } else {
        chr(static_cast<char>(c));
      }
    }
    chr('"');
  }
  void key(const char* k) { str(k); chr(':'); }
  void u32(uint32_t v) { char t[12]; snprintf(t, sizeof(t), "%lu", static_cast<unsigned long>(v)); raw(t); }
  void i32(int32_t v) { char t[12]; snprintf(t, sizeof(t), "%ld", static_cast<long>(v)); raw(t); }
  void f(double v, int places) { char t[24]; snprintf(t, sizeof(t), "%.*f", places, v); raw(t); }
  void boolean(bool v) { raw(v ? "true" : "false"); }
  void hex(const uint8_t* b, size_t n) {
    char t[2 * PUB_KEY_SIZE + 1];
    if (n > PUB_KEY_SIZE) n = PUB_KEY_SIZE;
    mesh::Utils::toHex(t, b, n);
    str(t);
  }

  size_t mark() const { return _len; }
  void rewind(size_t m) { _len = m; full = false; if (_cap) _buf[_len] = 0; }
  // Room left, keeping `reserve` bytes for closing brackets.
  bool roomFor(size_t n, size_t reserve) const { return !full && _len + n + reserve < _cap; }

  bool full;

private:
  void put(const char* s, size_t n) {
    if (full || _len + n + 1 > _cap) { full = true; return; }
    memcpy(&_buf[_len], s, n);
    _len += n;
    _buf[_len] = 0;
  }
  char* _buf;
  size_t _cap;
  size_t _len;
};

bool queryValue(const char* query, const char* key, char* out, size_t out_size) {
  return query != nullptr && httpd_query_key_value(query, key, out, out_size) == ESP_OK;
}

// Use integer kHz and Hz on the wire, like the companion protocol.
bool radioInt(const char* query, const char* key, int low, int high, int& value) {
  char buf[10];
  if (!queryValue(query, key, buf, sizeof(buf))) return false;
  const char* digits = buf + (buf[0] == '-');
  if (!*digits || strspn(digits, "0123456789") != strlen(digits)) return false;
  value = atoi(buf);
  return value >= low && value <= high;
}

#ifdef MIN_LORA_TX_POWER
constexpr int minTxDbm = MIN_LORA_TX_POWER;
#else
constexpr int minTxDbm = -9;
#endif
#if defined(USE_SX1276)
constexpr int maxFreqKhz = 1020000;
#elif defined(USE_SX1262) || defined(USE_LR1110)
constexpr int maxFreqKhz = 960000;
#elif defined(USE_SX1268)
constexpr int maxFreqKhz = 810000;
#else
constexpr int maxFreqKhz = 2500000;
#endif

#if defined(USE_SX1268)
constexpr int minFreqKhz = 410000;
#elif defined(SERENITY_24GHZ_ONLY)
constexpr int minFreqKhz = 2400000;
#elif defined(SERENITY_DUAL_BAND_RX)
constexpr int minFreqKhz = 863000;
#else
constexpr int minFreqKhz = 150000;
#endif

bool validFrequency(int khz) {
  if (khz < minFreqKhz || khz > maxFreqKhz) return false;
#if defined(USE_SX1276)
  return khz <= 175000 || (khz >= 395000 && khz <= 525000) || khz >= 862000;
#elif defined(SERENITY_DUAL_BAND_RX)
  return khz <= 928000 || khz >= 2400000;
#elif defined(USE_LR1121)
  return khz <= 960000 || (khz >= 1900000 && khz <= 2200000) || khz >= 2400000;
#else
  return true;
#endif
}

constexpr int bandwidthsHz[] = {
#if defined(USE_SX1262) || defined(USE_SX1268) || defined(USE_SX1276)
    7800, 10400, 15600, 20800, 31250, 41700,
#endif
    62500, 125000, 250000, 500000,
#if defined(USE_LR1121)
    203125, 406250,
#endif
};

bool validBandwidth(int hz) {
  for (int bw : bandwidthsHz) if (hz == bw) return true;
  return false;
}

void error(Json& j, int* status, int code, const char* message) {
  j.rewind(0);
  j.raw("{");
  j.key("error");
  j.str(message);
  j.raw("}");
  *status = code;
}

// True when the `len` bytes of `s` are whole UTF-8 characters with no NUL.
bool isValidUtf8(const char* s, size_t len) {
  return len == 0 || mesh::validUtf8PrefixLength(s, len) == len;
}

// The slot in "c<slot>", or -1. Out-of-range numbers must not wrap round to another channel.
int channelSlot(const char* to) {
  const char* digits = to + 1;
  const size_t n = strlen(digits);
  if (to[0] != 'c' || n == 0 || n > 3 || strspn(digits, "0123456789") != n) return -1;
  const int slot = atoi(digits);
  return slot < MAX_GROUP_CHANNELS ? slot : -1;
}

const char* statusName(uint8_t st) {
  switch (st) {
    case FarscapeMsg::PENDING: return "pending";
    case FarscapeMsg::DELIVERED: return "delivered";
    case FarscapeMsg::UNCONFIRMED: return "unconfirmed";
    case FarscapeMsg::FAILED: return "failed";
    default: return "";
  }
}

}  // namespace

const char* MyMesh::webSend(const char* to, const char* body, size_t body_len, int* status) {
  *status = 400;
  if (body_len == 0) {
    return "missing destination or text";
  }
  if (!isValidUtf8(body, body_len)) {
    return "text is not valid UTF-8";
  }
  char text[MAX_TEXT_LEN + 1];
  const uint32_t ts = getRTCClock()->getCurrentTimeUnique();
  if (to[0] == 'c') {
    int idx = channelSlot(to);
    ChannelDetails ch;
    if (idx < 0 || !getChannel(idx, ch) || ch.name[0] == 0) {
      *status = 404;
      return "no such channel";
    }
    int limit = MAX_TEXT_LEN - (int)strlen(_prefs.node_name) - 2;
    if ((int)body_len > limit) {
      return "text too long for one channel message";
    }
    memcpy(text, body, body_len);
    text[body_len] = 0;
    if (!sendGroupMessage(ts, ch.channel, _prefs.node_name, text, body_len)) {
      *status = 503;
      return "radio busy, try again";
    }
    farscape.recordOutgoingChannel(idx, _prefs.node_name, ts, text);
  } else if (to[0] == 'd' && strlen(&to[1]) == 2 * PUB_KEY_SIZE) {
    uint8_t key[PUB_KEY_SIZE];
    if (!mesh::Utils::fromHex(key, PUB_KEY_SIZE, &to[1])) {
      return "bad contact key";
    }
    ContactInfo* c = lookupContactByPubKey(key, PUB_KEY_SIZE);
    if (c == NULL) {
      *status = 404;
      return "no such contact";
    }
    if (body_len > MAX_TEXT_LEN) {
      return "text too long for one message";
    }
    memcpy(text, body, body_len);
    text[body_len] = 0;
    uint32_t expected_ack = 0, est_timeout = 0;
    int result = sendMessage(*c, ts, 0, text, expected_ack, est_timeout);
    farscape.recordOutgoingDirect(c->id.pub_key, c->name, ts, text, result == MSG_SEND_FAILED ? 0 : expected_ack,
                                  est_timeout, result == MSG_SEND_FAILED);
    if (result == MSG_SEND_FAILED) {
      *status = 503;
      return "could not send, try again";
    }
  } else {
    return "bad destination";
  }
  *status = 200;
  return nullptr;
}

// Only a persistent AFK rule is stored. No outgoing transmission is replayed on boot.
static constexpr char kAwayFile[] = "/serenity_afk_v1";

void MyMesh::loadAwayReply() {
  FILESYSTEM* fs = _store->getPrimaryFS();
  if (!fs || !fs->exists(kAwayFile)) return;
  File f = fs->open(kAwayFile, "r");
  AwayReply saved;
  if (!f || f.size() != sizeof(saved) ||
      f.read(reinterpret_cast<uint8_t*>(&saved), sizeof(saved)) != sizeof(saved) ||
      saved.to[65] || saved.text[MAX_TEXT_LEN] || strncmp(saved.text, "[Auto] ", 7) ||
      !saved.text[7] || !isValidUtf8(saved.text, strlen(saved.text))) return;
  uint8_t key[PUB_KEY_SIZE];
  if (strcmp(saved.to, "all") && (saved.to[0] != 'd' || strlen(saved.to) != 65 ||
      !mesh::Utils::fromHex(key, PUB_KEY_SIZE, saved.to + 1))) return;
  away = saved;
  alwaysAway = true;
}

void MyMesh::sendAwayReply() {
  uint8_t key[PUB_KEY_SIZE];
  mesh::Utils::fromHex(key, PUB_KEY_SIZE, replyTo + 1);
  ContactInfo* c = lookupContactByPubKey(key, PUB_KEY_SIZE);
  int status;
  const char* why = c && c->type == ADV_TYPE_CHAT
      ? webSend(replyTo, away.text, strlen(away.text), &status) : "Companion no longer saved";
  replyTo[0] = 0;
  StrHelper::strncpy(lastReply, why ? why : "Reply submitted to radio", sizeof(lastReply));
  if (!alwaysAway) away = AwayReply{};
  farscape.noteConfigChange();
}

void MyMesh::runCli(const char* command, char* reply, size_t reply_size) {
  char cmd[sizeof(cli_command) + 64];
  char out[192];
  out[0] = 0;
  StrHelper::strncpy(cmd, command, sizeof(cmd));
  if (!handleCommand(cmd, 0, out)) {
    StrHelper::strncpy(out, "Unknown command", sizeof(out));
  }
  StrHelper::strncpy(reply, out, reply_size);
  // set name, set radio, set tx and the like: a connected app shows the node's name and radio from SELF_INFO
  if (strncmp(command, "set ", 4) == 0) pushSelfInfoToApp();
}

void MyMesh::pushChannelToApp(int idx) {
  if (!_serial->isConnected()) return;
  ChannelDetails ch;
  if (!getChannel(idx, ch)) return;
  int i = 0;
  out_frame[i++] = kRespChannelInfo;
  out_frame[i++] = (uint8_t)idx;
  memset(&out_frame[i], 0, 32);
  StrHelper::strncpy((char*)&out_frame[i], ch.name, 32);
  i += 32;
  memcpy(&out_frame[i], ch.channel.secret, 16);  // as CMD_GET_CHANNEL: 128-bit keys only
  i += 16;
  _serial->writeFrame(out_frame, i);
}

void MyMesh::pushSelfInfoToApp() {
  if (!_serial->isConnected()) return;
  // laid out as MyMesh.cpp's answer to CMD_APP_START
  int i = 0;
  out_frame[i++] = kRespSelfInfo;
  out_frame[i++] = ADV_TYPE_CHAT;
  out_frame[i++] = _prefs.tx_power_dbm;
  out_frame[i++] = MAX_LORA_TX_POWER;
  memcpy(&out_frame[i], self_id.pub_key, PUB_KEY_SIZE);
  i += PUB_KEY_SIZE;
  int32_t lat = sensors.node_lat * 1000000.0;
  int32_t lon = sensors.node_lon * 1000000.0;
  memcpy(&out_frame[i], &lat, 4);
  i += 4;
  memcpy(&out_frame[i], &lon, 4);
  i += 4;
  out_frame[i++] = _prefs.multi_acks;
  out_frame[i++] = _prefs.advert_loc_policy;
  out_frame[i++] = (_prefs.telemetry_mode_env << 4) | (_prefs.telemetry_mode_loc << 2) | (_prefs.telemetry_mode_base);
  out_frame[i++] = _prefs.manual_add_contacts;
  uint32_t freq = _prefs.freq * 1000;
  memcpy(&out_frame[i], &freq, 4);
  i += 4;
  uint32_t bw = _prefs.bw * 1000;
  memcpy(&out_frame[i], &bw, 4);
  i += 4;
  out_frame[i++] = _prefs.sf;
  out_frame[i++] = _prefs.cr;
  int tlen = strlen(_prefs.node_name);
  memcpy(&out_frame[i], _prefs.node_name, tlen);
  i += tlen;
  _serial->writeFrame(out_frame, i);
}

// The site survey. GET: the state, and saved readings from `from` on, as many as fit; `next` is where to carry on.
// POST ?action=: start, edit&i= (body: "label\nlatitude, longitude"), stop, config&pings=&auto=&target=, delete&i=, clear.
bool MyMesh::handleSurveyApi(bool is_post, const char* query, const char* body, char* reply, size_t reply_size,
                             int* status) {
  Json j(reply, reply_size);
  char arg[2 * PUB_KEY_SIZE + 1];
  const uint32_t now = millis();
  auto number = [&](const char* key, unsigned max, unsigned& value) {
    if (!queryValue(query, key, arg, sizeof(arg)) || !arg[0] || strlen(arg) > 5 ||
        strspn(arg, "0123456789") != strlen(arg)) return false;
    value = atoi(arg);
    return value <= max;
  };

  if (is_post) {
    char action[10] = {};
    queryValue(query, "action", action, sizeof(action));
    unsigned i = 0;
    SiteSurvey::Point p;
    if (!strcmp(action, "start") || !strcmp(action, "edit")) {
      const char* end = strchr(body, '\n');
      int32_t lat = SiteSurvey::kNoPosition, lon = SiteSurvey::kNoPosition;
      if (end && end[strspn(end, " \r\n")] && !SiteSurvey::parsePosition(end + 1, lat, lon)) {
        error(j, status, 400, "Enter the position as latitude, longitude in degrees");
        return true;
      }
      char label[SiteSurvey::kLabelSize];
      SiteSurvey::copyLabel(label, body, end ? end - body : SIZE_MAX);
      if (action[0] == 'e') {
        if (!number("i", 65535, i) || !survey_log.read(i, p) || p.deleted) {
          error(j, status, 404, "That reading is gone");
          return true;
        }
        memcpy(p.label, label, sizeof(p.label));
        p.lat = lat;
        p.lon = lon;
        if (!survey_log.rewrite(i, p)) { error(j, status, 500, "Could not write to flash"); return true; }
      } else if (survey_log.isFull()) {
        error(j, status, 409, "The survey log is full. Export it, then clear it");
        return true;
      } else if (!survey.start(now, label, lat, lon)) {
        error(j, status, 409, survey.active() ? "A reading is in progress" : survey.error);
        return true;
      }
    } else if (!strcmp(action, "stop")) {
      survey.stop();
    } else if (!strcmp(action, "config")) {
      unsigned pings, secs;
      uint8_t key[PUB_KEY_SIZE];
      const bool numbers = number("pings", SiteSurvey::kMaxPings, pings) && number("auto", 3600, secs);
      arg[0] = 0;
      queryValue(query, "target", arg, sizeof(arg));
      if (!numbers || (arg[0] && (strlen(arg) != 2 * PUB_KEY_SIZE || !mesh::Utils::fromHex(key, PUB_KEY_SIZE, arg)))) {
        error(j, status, 400, "Invalid survey settings");
        return true;
      }
      if (survey.active()) { error(j, status, 409, "A reading is in progress"); return true; }
      const bool target = arg[0] != 0;
      if (survey.pings != pings || survey.hasTarget != target ||
          (target && memcmp(survey.target, key, SiteSurvey::kKeySize))) {
        survey.pings = pings;
        survey.hasTarget = target;
        if (target) memcpy(survey.target, key, SiteSurvey::kKeySize);
        if (!survey_log.saveSettings(survey)) { error(j, status, 500, "Could not write to flash"); return true; }
      }
      if (secs != survey.autoSecs) survey.setAuto(secs, now);
    } else if (!strcmp(action, "delete")) {
      if (!number("i", 65535, i) || !survey_log.read(i, p)) { error(j, status, 404, "That reading is gone"); return true; }
      p.deleted = 1;
      if (!survey_log.rewrite(i, p)) { error(j, status, 500, "Could not write to flash"); return true; }
    } else if (!strcmp(action, "clear")) {
      if (survey.active()) { error(j, status, 409, "A reading is in progress"); return true; }
      if (!survey_log.clear()) { error(j, status, 500, "Could not write to flash"); return true; }
    } else {
      error(j, status, 400, "Unknown survey action");
      return true;
    }
    j.raw("{\"ok\":true}");
    return true;
  }

  auto snr = [&](int8_t v) { if (v == SiteSurvey::kNoSnr) j.raw("null"); else j.f(v / 4.0, 2); };
  auto writePoint = [&](int index, const SiteSurvey::Point& p) {
    j.raw("{\"i\":"); j.i32(index);
    j.raw(",\"t\":"); j.u32(p.time);
    j.raw(",\"label\":"); j.str(p.label);
    j.raw(",\"pos\":");
    if (p.hasPosition()) { j.chr('['); j.f(p.lat / 1e6, 6); j.chr(','); j.f(p.lon / 1e6, 6); j.chr(']'); }
    else j.raw("null");
    j.raw(",\"radio\":["); j.f(p.freqKhz / 1000.0, 3); j.chr(','); j.f(p.bwHz / 1000.0, 2); j.chr(',');
    j.u32(p.sf); j.chr(','); j.u32(p.cr); j.chr(','); j.i32(p.txPower);
    j.raw("],\"noise\":"); j.i32(p.noise);
    j.raw(",\"grade\":"); j.u32(SiteSurvey::grade(p));
    j.raw(",\"nodes\":[");
    for (int n = 0; n < p.nodeCount; ++n) {
      const auto& node = p.nodes[n];
      const ContactInfo* c = lookupContactByPubKey(node.key, SiteSurvey::kKeySize);
      if (n) j.chr(',');
      j.raw("{\"key\":"); j.hex(node.key, SiteSurvey::kKeySize);
      j.raw(",\"name\":"); j.str(c ? c->name : "");
      j.raw(",\"type\":"); j.u32(node.type);
      j.raw(",\"out\":["); snr(node.outAvg); j.chr(','); snr(node.outMin);
      j.raw("],\"in\":["); snr(node.inAvg); j.chr(','); snr(node.inMin);
      j.raw("],\"rssi\":");
      if (node.inAvg == SiteSurvey::kNoSnr) j.raw("null"); else j.i32(node.rssi);
      j.raw(",\"margin\":");
      if (node.inAvg == SiteSurvey::kNoSnr) j.raw("null"); else j.f(SiteSurvey::margin4(node, p.sf) / 4.0, 1);
      j.raw(",\"sent\":"); j.u32(node.sent); j.raw(",\"got\":"); j.u32(node.got);
      j.raw(",\"grade\":"); j.u32(SiteSurvey::grade(node, p.sf)); j.chr('}');
    }
    j.raw("]}");
  };

  j.raw("{\"epoch\":"); j.u32(survey_log.epoch());
  j.raw(",\"count\":"); j.u32(survey_log.count());
  j.raw(",\"max\":"); j.u32(SurveyLog::kMaxPoints);
  j.raw(",\"full\":"); j.boolean(survey_log.isFull());
  j.raw(",\"phase\":"); j.u32(survey.phase());
  j.raw(",\"done\":"); j.u32(survey.pingsDone());
  j.raw(",\"total\":"); j.u32(survey.pingsTotal());
  j.raw(",\"wait\":"); j.u32(survey.waitSecs(now));
  j.raw(",\"pings\":"); j.u32(survey.pings);
  j.raw(",\"auto\":"); j.u32(survey.autoSecs);
  j.raw(",\"target\":");
  if (survey.hasTarget) j.hex(survey.target, SiteSurvey::kKeySize); else j.raw("\"\"");
  j.raw(",\"error\":"); j.str(survey.error);
  j.raw(",\"noise\":"); j.i32(radio_driver.getNoiseFloor());
  LocationProvider* gps = sensors.getLocationProvider();
  j.raw(",\"gps\":");  // null without one, else seconds since its last fix, -1 for never
  if (!gps || !sensors.isGPSDetected()) j.raw("null");
  else j.i32(gps->getLastFixAge() > 86400 ? -1 : gps->getLastFixAge());
  j.raw(",\"live\":");
  if (survey.active()) writePoint(-1, survey.point); else j.raw("null");
  j.raw(",\"points\":[");
  unsigned from = 0, next = 0;
  if (!number("from", 65535, from)) from = survey_log.count();
  bool first = true;
  for (next = from; next < survey_log.count(); ++next) {
    SiteSurvey::Point p;
    if (!survey_log.read(next, p) || p.deleted) continue;
    const size_t mark = j.mark();
    if (!first) j.chr(',');
    writePoint(next, p);
    if (!j.roomFor(0, 24)) {
      j.rewind(mark);
      break;
    }
    first = false;
  }
  j.raw("],\"next\":"); j.u32(next); j.chr('}');
  if (j.full) error(j, status, 500, "Survey reply too large");
  return true;
}

bool MyMesh::handleWebApi(bool is_post, const char* op, const char* query, const char* body, size_t body_len,
                          char* reply, size_t reply_size, int* status) {
  Json j(reply, reply_size);
  *status = 200;

  if (!strcmp(op, "survey")) return handleSurveyApi(is_post, query, body, reply, reply_size, status);

  // Fetch the shared regional list once per Settings session, never on each state poll.
  if (!is_post && strcmp(op, "presets") == 0) {
    j.raw("[");
    bool first = true;
    for (const auto& p : radiopresets::kPresets) {
      if (!validFrequency(lroundf(p.freq * 1000))) continue;
      if (!first) j.raw(",");
      first = false;
      j.raw("["); j.str(p.title);
      j.raw(","); j.f(p.freq, 3);
      j.raw(","); j.f(p.bw, 3);
      j.raw(","); j.u32(p.sf);
      j.raw(","); j.u32(p.cr);
      j.raw(","); j.u32(p.path_hash_size);
      j.raw("]");
    }
    j.raw("]");
    if (j.full) error(j, status, 500, "preset list too large");
    return true;
  }

  if (!is_post && !strcmp(op, "diagnostics")) {
    const uint32_t uptime = esp_timer_get_time() / 1000000;
    const auto* tables = static_cast<SimpleMeshTables*>(getTables());
    j.raw("{"); j.key("boot"); j.u32(farscape.bootId());
    auto field = [&](const char* key, uint32_t value) { j.chr(','); j.key(key); j.u32(value); };
    field("uptime", uptime);
    field("rx", radio_driver.getPacketsRecv());
    field("tx", radio_driver.getPacketsSent());
    field("errors", radio_driver.getPacketsRecvErrors());
    field("failed", diagnostics.failures);
    field("rxDirect", getNumRecvDirect()); field("rxFlood", getNumRecvFlood());
    field("txDirect", getNumSentDirect()); field("txFlood", getNumSentFlood());
    field("dupDirect", tables->getNumDirectDups()); field("dupFlood", tables->getNumFloodDups());
    field("rxMs", getReceiveAirTime()); field("txMs", getTotalAirTime());
    field("budget", getRemainingTxBudget());
    field("budgetMax", getDutyCycleWindowMs() / (1.0f + getAirtimeBudgetFactor()));
    field("queued", _mgr->getOutboundTotal()); field("free", _mgr->getFreeCount());
    field("offline", offline_queue_len); field("offlineMax", OFFLINE_QUEUE_SIZE);
    field("flags", _err_flags); field("cad", getCADEnabled());
    field("repeat", _prefs.isRepeatEn()); field("hash", _prefs.path_hash_mode + 1);
    field("sf", _prefs.sf); field("cr", _prefs.cr);
    j.raw(","); j.key("freq"); j.f(_prefs.freq, 3);
    j.raw(","); j.key("bw"); j.f(_prefs.bw, 3);
    j.raw(","); j.key("power"); j.i32(_prefs.tx_power_dbm);
    j.raw(","); j.key("noise"); j.i32(radio_driver.getNoiseFloor());
    field("heap", ESP.getFreeHeap()); field("minHeap", ESP.getMinFreeHeap());
    j.raw(","); j.key("mv"); j.i32(board.getBattMilliVolts());
    field("app", _serial->isConnected());
    j.raw(","); j.key("wifi"); j.i32(WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
    j.raw(","); j.key("build"); j.str(SERENITY_BUILD);
    j.raw(","); j.key("version"); j.str(SERENITY_VERSION);
    j.raw(","); j.key("mesh"); j.str(FIRMWARE_VERSION);

    unsigned saved = 0, repeaters = 0, local = 0, routed = 0, unknown = 0, recent = 0;
    const uint32_t now = getRTCClock()->getCurrentTime();
    const int total = getNumContacts();
    for (int i = 0; i < total; ++i) {
      ContactInfo c;
      if (!getSavedContact(i, c)) continue;
      ++saved;
      if (c.type == ADV_TYPE_REPEATER) ++repeaters;
      if (c.out_path_len == OUT_PATH_UNKNOWN) ++unknown;
      else if (c.out_path_len & 63) ++routed;
      else ++local;
      if (now >= kMinSaneEpoch && now >= c.last_advert_timestamp && now - c.last_advert_timestamp < 86400) ++recent;
    }
    field("saved", saved); field("capacity", MAX_CONTACTS);
    field("repeaters", repeaters); field("local", local); field("routed", routed); field("unknown", unknown);
    field("recent", recent); field("clock", now >= kMinSaneEpoch);
    unsigned delivery[5] = {}, incoming = 0, channels = 0;
    for (int i = 0; i < farscape.historyCount(); ++i) {
      const auto* msg = farscape.historyAt(i);
      if (!msg || msg->kind == FarscapeMsg::DELETED) continue;
      if (!msg->out) ++incoming;
      else if (msg->kind == FarscapeMsg::CHANNEL) ++channels;
      else if (msg->status < 5) ++delivery[msg->status];
    }
    field("incoming", incoming); field("channels", channels);
    field("pending", delivery[FarscapeMsg::PENDING]); field("delivered", delivery[FarscapeMsg::DELIVERED]);
    field("unconfirmed", delivery[FarscapeMsg::UNCONFIRMED]); field("sendFailed", delivery[FarscapeMsg::FAILED]);
    j.raw(","); j.key("events"); j.chr('[');
    for (unsigned i = 0; i < diagnostics.count; ++i) {
      const auto& e = diagnostics.newest(i);
      if (i) j.chr(',');
      j.chr('['); j.u32(uptime - e.seconds); j.chr(','); j.u32(e.direction);
      j.chr(','); j.u32(e.type); j.chr(','); j.i32(e.hops); j.chr(','); j.u32(e.bytes);
      j.chr(','); j.i32(e.rssi); j.chr(','); j.f(e.snr4 / 4.0, 2); j.chr(']');
    }
    j.raw("]}");
    if (j.full) error(j, status, 500, "Diagnostics too large");
    return true;
  }

  if (!is_post && strcmp(op, "state") == 0) {
    j.raw("{");
    j.key("boot"); j.u32(farscape.bootId());
    j.raw(","); j.key("rev"); j.u32(farscape.latestRev());
    j.raw(","); j.key("cfg"); j.u32(farscape.configRev());
    j.raw(","); j.key("name"); j.str(_prefs.node_name);
    j.raw(","); j.key("key"); j.hex(self_id.pub_key, PUB_KEY_SIZE);
    j.raw(","); j.key("time"); j.u32(getRTCClock()->getCurrentTime());
    j.raw(","); j.key("version"); j.str(FIRMWARE_VERSION);
    j.raw(","); j.key("serenityVersion"); j.str(SERENITY_VERSION);
#ifdef DISPLAY_CLASS
    if (ui_task.hasDisplay()) {
      j.raw(","); j.key("screenInvert"); j.u32(_prefs.ui_invert);
      j.raw(","); j.key("screenOff"); j.u32(_prefs.ui_auto_off_blank);
      j.raw(","); j.key("paper"); j.boolean(ui_task.isPaper());
#ifdef TDECK_DEVICE_UI
      j.raw(","); j.key("deck"); j.boolean(true);
#endif
      j.raw(","); j.key("display"); j.raw("[");
      j.u32(_prefs.ui_auto_off_delay); j.chr(','); j.u32(_prefs.ui_font); j.chr(',');
      j.u32(_prefs.ui_private); j.chr(','); j.u32(_prefs.ui_night_start); j.chr(',');
      j.u32(_prefs.ui_night_end); j.chr(','); j.u32(_prefs.ui_dashboard); j.chr(',');
      j.u32(_prefs.ui_clock_step); j.chr(','); j.u32(_prefs.ui_max_partial); j.chr(']');
    }
#endif
    const esp_partition_t* slot = esp_ota_get_next_update_partition(nullptr);
    j.raw(","); j.key("build"); j.str(SERENITY_BUILD);
    j.raw(","); j.key("rollback"); j.boolean(recovery::previous() != nullptr);
    j.raw(","); j.key("away");
    if (away.to[0]) {
      j.raw("{"); j.key("to"); j.str(away.to);
      j.raw(","); j.key("always"); j.boolean(alwaysAway);
      j.raw(","); j.key("text"); j.str(away.text + 7); j.chr('}');
    } else j.raw("null");
    j.raw(","); j.key("lastReply"); j.str(lastReply);
    j.raw(","); j.key("uptime"); j.u32(esp_timer_get_time()/1000000);
    j.raw(","); j.key("heap"); j.u32(ESP.getFreeHeap());
    j.raw(","); j.key("storage"); j.u32(SPIFFS.totalBytes()-SPIFFS.usedBytes());
    int mv = board.getBattMilliVolts();
    j.raw(","); j.key("mv"); j.i32(mv);
    j.raw(","); j.key("battery"); j.i32(screen::battery(mv));
    j.raw(","); j.key("signal"); j.i32(WiFi.status()==WL_CONNECTED ? WiFi.RSSI() : 0);
    j.raw(","); j.key("noise"); j.i32(radio_driver.getNoiseFloor());
    j.raw(","); j.key("otaSize"); j.u32(slot ? slot->size : 0);
    j.raw(","); j.key("radio"); j.raw("{");
    j.key("freq"); j.f(_prefs.freq, 3);
    j.raw(","); j.key("bw"); j.f(_prefs.bw, 3);
    j.raw(","); j.key("sf"); j.u32(_prefs.sf);
    j.raw(","); j.key("cr"); j.u32(_prefs.cr);
    j.raw(","); j.key("tx"); j.i32(_prefs.tx_power_dbm);
    j.raw(","); j.key("minTx"); j.i32(minTxDbm);
    j.raw(","); j.key("bandwidths"); j.raw("[");
    for (int bw : bandwidthsHz) {
      if (bw != bandwidthsHz[0]) j.raw(",");
      j.i32(bw);
    }
    j.raw("]");
    j.raw(","); j.key("maxTx"); j.i32(MAX_LORA_TX_POWER);
    j.raw(","); j.key("minFreq"); j.i32(minFreqKhz / 1000);
    j.raw(","); j.key("maxFreq"); j.i32(maxFreqKhz / 1000);
    j.raw(","); j.key("hash"); j.u32(_prefs.path_hash_mode + 1);
    j.raw(","); j.key("repeat"); j.boolean(_prefs.isRepeatEn());
    j.raw("}");
    NetworkService& net = farscape.network();
    j.raw(","); j.key("wifi"); j.raw("{");
    j.key("ssid"); j.str(net.getWifiSSID());
    j.raw(","); j.key("powerSave"); j.str(net.getWifiPowerSave());
    j.raw(","); j.key("connected"); j.boolean(net.isWifiConnected());
    j.raw(","); j.key("ip"); j.str(net.isWifiConnected() ? WiFi.localIP().toString().c_str() : "");
    j.raw(","); j.key("setupNetwork"); j.boolean(net.isSetupApActive());
    j.raw(","); j.key("setupNetworkAllowed"); j.boolean(net.isSetupApEnabled());
    j.raw(","); j.key("apName"); j.str(net.getSetupApSsid());
    j.raw(","); j.key("apAlways"); j.boolean(net.isApAlways());
    j.raw(","); j.key("apPassword"); j.boolean(net.hasApPassword());
    j.raw("}");
    j.raw(","); j.key("tz"); j.i32(farscape.tzMinutes());
    j.raw(","); j.key("passwordRequired"); j.boolean(farscape.passwordRequired());
    j.raw(","); j.key("historySize"); j.u32(farscape.historyCapacity());
    j.raw(","); j.key("limits"); j.raw("{");
    j.key("direct"); j.u32(MAX_TEXT_LEN);
    j.raw(","); j.key("channel"); j.i32(MAX_TEXT_LEN - (int)strlen(_prefs.node_name) - 2);
    j.raw("}");
    j.raw(","); j.key("contacts"); j.i32(getNumContacts());
    j.raw(","); j.key("maxContacts"); j.i32(MAX_CONTACTS);
    j.raw(","); j.key("appConnected"); j.boolean(_serial->isConnected());
    j.raw(","); j.key("autoAdd"); j.raw("{");
    j.key("manual"); j.boolean((_prefs.manual_add_contacts & 1) != 0);
    j.raw(","); j.key("config"); j.u32(_prefs.autoadd_config);
    j.raw(","); j.key("hops"); j.u32(_prefs.autoadd_max_hops);
    j.raw("}");
#if defined(FARSCAPE_MQTT_BRIDGE)
    j.raw(","); j.key("mqtt"); j.raw("{"); j.key("unlocked"); j.boolean(farscape.isMqttPageOn()); j.raw("}");
#endif
    j.raw(","); j.key("channels"); j.raw("[");
    bool first = true;
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
      ChannelDetails ch;
      if (!getChannel(i, ch) || ch.name[0] == 0) continue;
      if (!first) j.raw(",");
      first = false;
      j.raw("{"); j.key("i"); j.i32(i); j.raw(","); j.key("name"); j.str(ch.name, sizeof(ch.name)); j.raw("}");
    }
    j.raw("]}");
    if (j.full) error(j, status, 500, "reply too large");
    return true;
  }

  if (strcmp(op, "room-login") == 0) {
    char hex[2 * PUB_KEY_SIZE + 2];
    uint8_t key[PUB_KEY_SIZE];
    if (!queryValue(query, "key", hex, sizeof(hex)) || strlen(hex) != 2 * PUB_KEY_SIZE ||
        !mesh::Utils::fromHex(key, PUB_KEY_SIZE, hex)) {
      error(j, status, 400, "Invalid room key");
      return true;
    }
    ContactInfo* room = lookupContactByPubKey(key, PUB_KEY_SIZE);
    if (!room || room->type != ADV_TYPE_ROOM) {
      error(j, status, 404, "Choose a saved room server");
      return true;
    }
    if (is_post) {
      if (body_len > 15 || !isValidUtf8(body, body_len)) {
        error(j, status, 400, "Room passwords must be at most 15 UTF-8 bytes");
        return true;
      }
      if (roomLogin.state == RoomLogin::Waiting) {
        error(j, status, 409, "Another room login is pending");
        return true;
      }
      uint32_t timeout;
      if (sendLogin(*room, body, timeout) == MSG_SEND_FAILED) {
        error(j, status, 503, "Could not send room login");
        return true;
      }
      // Match this room by full key without cancelling unrelated serial requests.
      memcpy(roomLogin.key, key, PUB_KEY_SIZE);
      roomLogin.deadline = futureMillis(timeout + 5000);
      roomLogin.state = RoomLogin::Waiting;
      ++roomLogin.id;
    }
    static const char* const states[] = {"idle", "waiting", "accepted", "rejected", "timeout", "interrupted", "full"};
    const bool same = memcmp(roomLogin.key, key, PUB_KEY_SIZE) == 0;
    j.raw("{"); j.key("id"); j.u32(same ? roomLogin.id : 0);
    j.raw(","); j.key("state"); j.str(states[same ? roomLogin.state : RoomLogin::Idle]); j.raw("}");
    return true;
  }

  if (!is_post && strcmp(op, "contacts") == 0) {
    char v[12];
    int offset = queryValue(query, "offset", v, sizeof(v)) ? atoi(v) : 0;
    int total = getNumContacts();
    if (offset < 0) offset = 0;
    j.raw("{"); j.key("total"); j.i32(total); j.raw(","); j.key("items"); j.raw("[");
    int idx = offset;
    bool first = true;
    for (; idx < total; idx++) {
      ContactInfo c;
      if (!getSavedContact(idx, c)) continue;
      size_t m = j.mark();
      if (!first) j.raw(",");
      j.raw("{"); j.key("key"); j.hex(c.id.pub_key, PUB_KEY_SIZE);
      j.raw(","); j.key("name"); j.str(c.name, sizeof(c.name));
      j.raw(","); j.key("type"); j.u32(c.type);
      j.raw(","); j.key("heard"); j.u32(c.last_advert_timestamp);
      j.raw(","); j.key("direct"); j.boolean(c.out_path_len != OUT_PATH_UNKNOWN);
      j.raw(","); j.key("fav"); j.boolean(c.isFav());
      j.raw("}");
      if (!j.roomFor(0, 32)) { j.rewind(m); break; }
      first = false;
    }
    j.raw("],"); j.key("next");
    if (idx < total) j.i32(idx); else j.raw("null");
    j.raw("}");
    return true;
  }

  if (!is_post && strcmp(op, "messages") == 0) {
    char v[12];
    uint32_t since = queryValue(query, "since", v, sizeof(v)) ? strtoul(v, nullptr, 10) : 0;
    j.raw("{"); j.key("boot"); j.u32(farscape.bootId());
    j.raw(","); j.key("rev"); j.u32(farscape.latestRev());
    // so the page reads the channels, settings and contacts again when an app (or the device's screen) changes them
    j.raw(","); j.key("cfg"); j.u32(farscape.configRev());
    j.raw(","); j.key("contacts"); j.i32(getNumContacts());
    j.raw(","); j.key("ctr"); j.u32(farscape.contactsRev());
    j.raw(","); j.key("rd"); j.u32(farscape.readRev());
    j.raw(","); j.key("items"); j.raw("[");
    bool more = false;
    bool first = true;
    uint32_t cursor = since;
    const FarscapeMsg* batch[32];  // about what one reply holds
    int have = 0, used = 0;
    while (true) {
      // next message changed after `cursor`, in change order
      if (used == have) {
        have = farscape.changedAfter(cursor, batch, 32);
        used = 0;
        if (have == 0) break;
      }
      const FarscapeMsg* next = batch[used++];
      size_t mk = j.mark();
      if (!first) j.raw(",");
      j.raw("{"); j.key("seq"); j.u32(next->seq);
      j.raw(","); j.key("rev"); j.u32(next->rev);
      if (next->kind == FarscapeMsg::DELETED) {
        // its conversation's history was cleared: browsers drop it
        j.raw(","); j.key("del"); j.boolean(true);
        j.raw("}");
        if (!j.roomFor(0, 32)) { j.rewind(mk); more = true; break; }
        first = false;
        cursor = next->rev;
        continue;
      }
      j.raw(","); j.key("ts"); j.u32(next->ts);
      j.raw(","); j.key("out"); j.boolean(next->out != 0);
      if (!next->out && next->rx.valid) {
        if (next->deadline_ms >= kMinSaneEpoch) { j.chr(','); j.key("received"); j.u32(next->deadline_ms); }
        j.chr(','); j.key("rssi"); j.i32(next->rx.rssi);
        j.chr(','); j.key("snr"); j.f(next->rx.snr4 / 4.0, 2);
        j.chr(','); j.key("hops"); j.i32(next->rx.hops == 255 ? -1 : next->rx.hops);
      }
      if (next->out && next->status == FarscapeMsg::DELIVERED && !next->ack && next->deadline_ms >= kMinSaneEpoch) {
        j.chr(','); j.key("delivered"); j.u32(next->deadline_ms);
      }
      if (next->status != FarscapeMsg::NONE) { j.raw(","); j.key("st"); j.str(statusName(next->status)); }
      if (next->kind == FarscapeMsg::CHANNEL) {
        j.raw(","); j.key("ch"); j.u32(next->channel);
      } else {
        j.raw(","); j.key("peer"); j.hex(next->peer, PUB_KEY_SIZE);
      }
      j.raw(","); j.key("name"); j.str(next->name, sizeof(next->name));
      j.raw(","); j.key("text"); j.str(next->text, sizeof(next->text));
      j.raw("}");
      if (!j.roomFor(0, 32)) { j.rewind(mk); more = true; break; }
      first = false;
      cursor = next->rev;
    }
    j.raw("],"); j.key("cursor"); j.u32(cursor);
    j.raw(","); j.key("more"); j.boolean(more);
    j.raw("}");
    return true;
  }

  if (!is_post && strcmp(op, "reads") == 0) {
    // The read marks the device keeps for every browser and its screen: {"rev":n,"c":{"<slot>":seq},"d":{"<16 hex
    // digits of the key>":seq}}
    j.raw("{"); j.key("rev"); j.u32(farscape.readRev());
    j.raw(","); j.key("floor"); j.u32(farscape.readFloor());  // everything up to here counts as read
    j.raw(","); j.key("c"); j.raw("{");
    bool first = true;
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
      const uint32_t seq = farscape.readMark(true, (uint8_t)i, nullptr);
      if (seq == 0) continue;
      if (!first) j.raw(",");
      first = false;
      char k[8];
      snprintf(k, sizeof(k), "%d", i);
      j.key(k); j.u32(seq);
    }
    j.raw("},"); j.key("d"); j.raw("{");
    first = true;
    const FarscapeWeb::ReadMark* dm = farscape.directReadMarks();
    for (int i = 0; i < FarscapeWeb::kReadMarks; i++) {
      if (dm[i].seq == 0) continue;
      if (!first) j.raw(",");
      first = false;
      char k[17];
      mesh::Utils::toHex(k, dm[i].key, sizeof(dm[i].key));
      j.key(k); j.u32(dm[i].seq);
    }
    j.raw("}}");
    return true;
  }

#if defined(FARSCAPE_MQTT_BRIDGE)
  // before the GET ops end below: op=mqtt is read with GET as well as saved with POST
  if (handleBridgeApi(is_post, op, query, body, body_len, reply, reply_size, status)) return true;
#endif

  if (!is_post) {
    return false;
  }

  if (!strcmp(op, "wifi-power")) {
    int mode;
    static const char* const modes[] = {"none", "min", "max"};
    if (!radioInt(query, "mode", 0, 2, mode)) {
      error(j, status, 400, "Invalid Wi-Fi power mode");
    } else if (!farscape.network().setWifiPowerSave(modes[mode])) {
      error(j, status, 500, "Could not save Wi-Fi power mode");
    } else {
      j.raw("{\"ok\":true}");
    }
    return true;
  }
  if (strcmp(op, "rollback") == 0) {
    const auto* previous = recovery::previous();
    if (!previous || body_len != strlen(SERENITY_BUILD) || memcmp(body, SERENITY_BUILD, body_len) ||
        esp_ota_set_boot_partition(previous) != ESP_OK) {
      error(j, status, 400, "Previous image unavailable or invalid");
    } else {
      rollback_at = millis() + 2000;
      j.raw("{\"ok\":true}");
    }
    return true;
  }
#ifdef DISPLAY_CLASS
  if (strcmp(op, "display") == 0) {
    int timeout, font, privacy, start, end, dashboard, step, partial;
    if (!ui_task.hasDisplay() || !radioInt(query,"timeout",0,3600,timeout) ||
        !radioInt(query,"font",0,2,font) || !radioInt(query,"privacy",0,1,privacy) ||
        !radioInt(query,"start",0,23,start) || !radioInt(query,"end",0,23,end) ||
        !radioInt(query,"dashboard",0,1,dashboard) || !radioInt(query,"step",1,60,step) ||
        !radioInt(query,"partial",0,255,partial)
#ifdef TDECK_DEVICE_UI
        || (timeout && timeout!=30 && timeout!=60 && timeout!=120 && timeout!=300 && timeout!=600)
#endif
        ) {
      error(j,status,400,"Invalid display settings");
      return true;
    }
    _prefs.ui_auto_off_delay = timeout;
    _prefs.ui_font = font;
    _prefs.ui_private = privacy;
    _prefs.ui_night_start = start;
    _prefs.ui_night_end = end;
    _prefs.ui_dashboard = dashboard;
    _prefs.ui_clock_step = step;
    _prefs.ui_max_partial = partial;
    savePrefs();
    ui_task.settingsChanged();
    j.raw("{\"ok\":true}");
    return true;
  }
#endif
  if (!strcmp(op, "away")) {
    char mode[10] = {};
    queryValue(query, "mode", mode, sizeof(mode));
    const bool off = !strcmp(mode, "off");
    const bool always = !strcmp(mode, "always");
    FILESYSTEM* fs = _store->getPrimaryFS();
    AwayReply next;
    if (off) {
      if (alwaysAway && (!fs || (fs->exists(kAwayFile) && !fs->remove(kAwayFile)))) {
        error(j,status,500,"Could not remove AFK reply"); return true;
      }
    } else {
      if (away.to[0]) { error(j,status,409,"Turn off the current auto-reply in Settings first"); return true; }
      if ((!always && strcmp(mode, "once")) || !queryValue(query,"to",next.to,sizeof(next.to)) ||
          !body_len || body_len + 7 > MAX_TEXT_LEN || !isValidUtf8(body,body_len)) {
        error(j,status,400,"Check reply mode and message length"); return true;
      }
      if (!always || strcmp(next.to, "all")) {
        uint8_t key[PUB_KEY_SIZE];
        ContactInfo* c = nullptr;
        if (next.to[0]=='d' && strlen(next.to)==65 && mesh::Utils::fromHex(key,PUB_KEY_SIZE,next.to+1))
          c = lookupContactByPubKey(key,PUB_KEY_SIZE);
        if (!c || c->type != ADV_TYPE_CHAT) { error(j,status,400,"Choose a saved companion"); return true; }
      }
      snprintf(next.text,sizeof(next.text),"[Auto] %.*s",(int)body_len,body);
      if (always) {
        File f = fs ? fs->open(kAwayFile, "w") : File();
        if (!f || f.write(reinterpret_cast<const uint8_t*>(&next), sizeof(next)) != sizeof(next)) {
          error(j,status,500,"Could not save AFK reply"); return true;
        }
      }
    }
    away = next;
    alwaysAway = always;
    lastReply[0] = replyTo[0] = 0;
    farscape.noteConfigChange();
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "read") == 0) {
    // ?to=c<slot>|d<64 hex digits>&seq=<the newest message seen>
    char to[72], v[12];
    uint32_t seq = queryValue(query, "seq", v, sizeof(v)) ? strtoul(v, nullptr, 10) : 0;
    if (!queryValue(query, "to", to, sizeof(to)) || seq == 0) {
      error(j, status, 400, "missing conversation or seq");
      return true;
    }
    if (channelSlot(to) >= 0) {
      farscape.markRead(true, (uint8_t)channelSlot(to), nullptr, seq);
    } else {
      uint8_t key[PUB_KEY_SIZE];
      if (to[0] != 'd' || strlen(&to[1]) != 2 * PUB_KEY_SIZE || !mesh::Utils::fromHex(key, PUB_KEY_SIZE, &to[1])) {
        error(j, status, 400, "bad conversation");
        return true;
      }
      farscape.markRead(false, 0, key, seq);
    }
    j.raw("{\"ok\":true,\"rd\":"); j.u32(farscape.readRev()); j.raw("}");
    return true;
  }

  if (strcmp(op, "send") == 0) {
    char to[72];
    if (!queryValue(query, "to", to, sizeof(to)) || body_len == 0) {
      error(j, status, 400, "missing destination or text");
      return true;
    }
    const char* why = webSend(to, body, body_len, status);
    if (why != nullptr) {
      error(j, status, *status, why);
      return true;
    }
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "channel-add") == 0) {
    // body: "<name>" for a #hashtag channel, or "<name>\n<32 hex digit secret>"
    char line[96];
    size_t n = body_len < sizeof(line) - 1 ? body_len : sizeof(line) - 1;
    memcpy(line, body, n);
    line[n] = 0;
    char* secret_hex = strchr(line, '\n');
    if (secret_hex != nullptr) *secret_hex++ = 0;
    ChannelDetails ch;
    memset(&ch, 0, sizeof(ch));
    if (line[0] == 0 || strlen(line) >= sizeof(ch.name)) {
      error(j, status, 400, "channel name must be 1 to 31 bytes");
      return true;
    }
    StrHelper::strncpy(ch.name, line, sizeof(ch.name));
    if (secret_hex != nullptr && secret_hex[0] != 0) {
      if (strlen(secret_hex) != 32 || !mesh::Utils::fromHex(ch.channel.secret, 16, secret_hex)) {
        error(j, status, 400, "secret must be 32 hex digits");
        return true;
      }
    } else if (line[0] == '#') {
      uint8_t hash[32];
      mesh::Utils::sha256(hash, sizeof(hash), reinterpret_cast<const uint8_t*>(line), strlen(line));
      memcpy(ch.channel.secret, hash, 16);
    } else {
      error(j, status, 400, "private channels need a secret; hashtag channels start with #");
      return true;
    }
    int free_idx = -1;
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
      ChannelDetails existing;
      if (!getChannel(i, existing)) continue;
      if (existing.name[0] == 0) {
        if (free_idx < 0) free_idx = i;
      } else if (memcmp(existing.channel.secret, ch.channel.secret, 16) == 0) {
        error(j, status, 409, "that channel is already added");
        return true;
      }
    }
    if (free_idx < 0 || !setChannel(free_idx, ch)) {
      error(j, status, 409, "no free channel slots");
      return true;
    }
    saveChannels();
    pushChannelToApp(free_idx);
    j.raw("{\"ok\":true,\"i\":"); j.i32(free_idx); j.raw("}");
    return true;
  }

  if (strcmp(op, "channel-remove") == 0) {
    char v[8];
    int idx = queryValue(query, "i", v, sizeof(v)) ? atoi(v) : -1;
    ChannelDetails ch;
    if (idx < 0 || !getChannel(idx, ch) || ch.name[0] == 0) {
      error(j, status, 404, "no such channel");
      return true;
    }
    memset(&ch, 0, sizeof(ch));
    setChannel(idx, ch);
    saveChannels();
    pushChannelToApp(idx);
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "contact-add") == 0) {
    // ?key=<64 hex digits>&type=<1 companion, 2 repeater, 3 room server, 4 sensor>, body: the name
    char hex[2 * PUB_KEY_SIZE + 2], v[4];
    uint8_t key[PUB_KEY_SIZE];
    if (!queryValue(query, "key", hex, sizeof(hex)) || strlen(hex) != 2 * PUB_KEY_SIZE ||
        !mesh::Utils::fromHex(key, PUB_KEY_SIZE, hex)) {
      error(j, status, 400, "public key must be 64 hex digits");
      return true;
    }
    int type = queryValue(query, "type", v, sizeof(v)) ? atoi(v) : 0;
    if (type < ADV_TYPE_CHAT || type > ADV_TYPE_SENSOR) {
      error(j, status, 400, "type must be 1 to 4");
      return true;
    }
    ContactInfo c;
    memset((void*)&c, 0, sizeof(c));
    if (body_len == 0 || body_len >= sizeof(c.name) || !isValidUtf8(body, body_len)) {
      error(j, status, 400, "name must be 1 to 31 bytes of UTF-8");
      return true;
    }
    for (size_t i = 0; i < body_len; i++) {
      if (static_cast<unsigned char>(body[i]) < 0x20) {
        error(j, status, 400, "name can't contain control characters");
        return true;
      }
    }
    bool zero = true;
    for (int i = 0; i < PUB_KEY_SIZE; i++) zero = zero && key[i] == 0;
    if (zero || memcmp(key, self_id.pub_key, PUB_KEY_SIZE) == 0) {
      error(j, status, 400, "that public key can't be added");
      return true;
    }
    if (lookupContactByPubKey(key, PUB_KEY_SIZE) != NULL) {
      error(j, status, 409, "already in your contacts");
      return true;
    }
    memcpy(c.id.pub_key, key, PUB_KEY_SIZE);
    memcpy(c.name, body, body_len);
    c.name[body_len] = 0;
    c.type = type;
    c.out_path_len = OUT_PATH_UNKNOWN;  // sent by flood until a path is learned
    c.lastmod = getRTCClock()->getCurrentTime();
    if (!addContact(c)) {
      error(j, status, 409, "the contact list is full");
      return true;
    }
    dirty_contacts_expiry = futureMillis(LAZY_CONTACTS_WRITE_DELAY);
    if (_serial->isConnected()) writeContactRespFrame(kPushNewContact, c);
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "contact-remove") == 0) {
    char hex[2 * PUB_KEY_SIZE + 2];
    uint8_t key[PUB_KEY_SIZE];
    if (!queryValue(query, "key", hex, sizeof(hex)) || strlen(hex) != 2 * PUB_KEY_SIZE ||
        !mesh::Utils::fromHex(key, PUB_KEY_SIZE, hex)) {
      error(j, status, 400, "bad contact key");
      return true;
    }
    ContactInfo* c = lookupContactByPubKey(key, PUB_KEY_SIZE);
    if (c == NULL || !removeContact(*c)) {
      error(j, status, 404, "no such contact");
      return true;
    }
    _store->deleteBlobByKey(key, PUB_KEY_SIZE);
    dirty_contacts_expiry = futureMillis(LAZY_CONTACTS_WRITE_DELAY);
    if (_serial->isConnected()) {
      out_frame[0] = kPushContactDeleted;
      memcpy(&out_frame[1], key, PUB_KEY_SIZE);
      _serial->writeFrame(out_frame, 1 + PUB_KEY_SIZE);
    }
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "history-clear") == 0) {
    // ?to=c<slot> or d<64 hex digits>: the conversation's messages leave the device's history
    char to[72];
    int n;
    if (!queryValue(query, "to", to, sizeof(to))) {
      error(j, status, 400, "missing conversation");
      return true;
    }
    if (channelSlot(to) >= 0) {
      n = farscape.clearConversation(true, (uint8_t)channelSlot(to), nullptr);
    } else {
      uint8_t key[PUB_KEY_SIZE];
      if (to[0] != 'd' || strlen(&to[1]) != 2 * PUB_KEY_SIZE || !mesh::Utils::fromHex(key, PUB_KEY_SIZE, &to[1])) {
        error(j, status, 400, "bad conversation");
        return true;
      }
      n = farscape.clearConversation(false, 0, key);
    }
    j.raw("{\"ok\":true,\"cleared\":"); j.i32(n); j.raw("}");
    return true;
  }

  if (strcmp(op, "radio") == 0) {
    int freq, bw, sf, cr, tx, hash, repeat;
    if (!radioInt(query, "freq", minFreqKhz, maxFreqKhz, freq) || !validFrequency(freq) ||
        !radioInt(query, "bw", 7800, 500000, bw) || !validBandwidth(bw) ||
        !radioInt(query, "sf", 5, 12, sf) || !radioInt(query, "cr", 5, 8, cr) ||
        !radioInt(query, "tx", minTxDbm, MAX_LORA_TX_POWER, tx) ||
        !radioInt(query, "hash", 1, 3, hash) || !radioInt(query, "repeat", 0, 1, repeat)) {
      error(j, status, 400, "Invalid radio settings");
      return true;
    }
#if defined(USE_SX1276)
    if (sf < 6) {
      error(j, status, 400, "This radio requires SF6 or higher");
      return true;
    }
#endif
    if (repeat && !isValidClientRepeatFreq(freq)) {
      error(j, status, 400, "Turn off client repeat for this frequency");
      return true;
    }
    const float mhz = freq / 1000.0f, khz = bw / 1000.0f;
    const bool tune = _prefs.freq != mhz || _prefs.bw != khz || _prefs.sf != sf || _prefs.cr != cr;
    const bool power = _prefs.tx_power_dbm != tx;
    if (tune || power || _prefs.path_hash_mode != hash - 1 || _prefs.isRepeatEn() != bool(repeat)) {
      if ((tune || power) && !radio_driver.prepareForRetune()) {
        error(j, status, 503, "Radio busy, try again");
        return true;
      }
      _prefs.freq = mhz;
      _prefs.bw = khz;
      _prefs.sf = sf;
      _prefs.cr = cr;
      _prefs.tx_power_dbm = tx;
      _prefs.path_hash_mode = hash - 1;
      _prefs.setRepeatEn(repeat != 0);
      savePrefs();
      if (tune) radio_driver.setParams(mhz, khz, sf, cr);
      // A band change can also change which power amplifier is used.
      if (tune || power) radio_driver.setTxPower(tx);
      pushSelfInfoToApp();
    }
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "autoadd") == 0) {
    // ?manual=0|1&config=<bits: 1 overwrite oldest, 2 companions, 4 repeaters, 8 room servers, 16 sensors>&hops=<0-64>
    char v[8];
    if (!queryValue(query, "manual", v, sizeof(v))) {
      error(j, status, 400, "missing settings");
      return true;
    }
    bool manual = v[0] == '1';
    int config = queryValue(query, "config", v, sizeof(v)) ? atoi(v) : _prefs.autoadd_config;
    int hops = queryValue(query, "hops", v, sizeof(v)) ? atoi(v) : _prefs.autoadd_max_hops;
    if (config < 0 || config > 31 || hops < 0 || hops > 64) {
      error(j, status, 400, "bad settings");
      return true;
    }
    _prefs.manual_add_contacts = (_prefs.manual_add_contacts & ~1) | (manual ? 1 : 0);
    _prefs.autoadd_config = config;
    _prefs.autoadd_max_hops = hops;
    savePrefs();
    pushSelfInfoToApp();  // carries manual_add_contacts
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "advert") == 0) {
    char v[4];
    bool flood = queryValue(query, "flood", v, sizeof(v)) && v[0] == '1';
    mesh::Packet* pkt = _prefs.advert_loc_policy == ADVERT_LOC_NONE
                            ? createSelfAdvert(_prefs.node_name)
                            : createSelfAdvert(_prefs.node_name, sensors.node_lat, sensors.node_lon);
    if (pkt == NULL) {
      error(j, status, 503, "radio busy, try again");
      return true;
    }
    if (flood) {
      TransportKey default_scope;
      memcpy(&default_scope.key, _prefs.default_scope_key, sizeof(default_scope.key));
      sendFloodScoped(default_scope, pkt, 0);
    } else {
      sendZeroHop(pkt);
    }
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "clock") == 0) {
    // the browser's clock, used when the device has no network time (e.g. on the setup network)
    char v[16];
    uint32_t t = queryValue(query, "t", v, sizeof(v)) ? strtoul(v, nullptr, 10) : 0;
    if (t < kMinSaneEpoch) {
      error(j, status, 400, "bad time");
      return true;
    }
    if (farscape.network().hasTimeSync()) {
      j.raw("{\"ok\":true,\"ignored\":true}");  // network time wins
      return true;
    }
    getRTCClock()->setCurrentTime(t);
    j.raw("{\"ok\":true}");
    return true;
  }

  return false;
}

#if defined(FARSCAPE_MQTT_BRIDGE)
// ---------- MQTT mesh bridge (hidden: the /mqtt page, turned on from the version line in the web page's Settings, or
// by typing skippy on the T-Deck's Device screen)

namespace {

constexpr const char* kBridgeFile = "/farscape_mqtt";
constexpr size_t kBridgeTextSize = 512;

bool bridgeHostOk(const char* h) {
  for (; *h; h++) {
    const char c = *h;
    if (!isalnum((unsigned char)c) && c != '.' && c != '-' && c != '_') return false;
  }
  return true;
}

bool printable(const char* s) {
  for (; *s; s++) {
    if ((unsigned char)*s < 0x20 || *s == 0x7f) return false;
  }
  return true;
}

bool setText(char* dest, size_t size, const char* v) {
  if (strlen(v) >= size || !printable(v)) return false;
  StrHelper::strncpy(dest, v, size);
  return true;
}

// Applies one setting. Returns why it can't be used, or nullptr.
const char* applyBridgeSetting(MQTTBridgeConfig& c, const char* k, const char* v) {
  if (strcmp(k, "enabled") == 0) c.enabled = v[0] == '1';
  else if (strcmp(k, "host") == 0) {
    if (!bridgeHostOk(v) || !setText(c.host, sizeof(c.host), v)) return "use a host name or address only, without http:// or a port";
  } else if (strcmp(k, "port") == 0) {
    const long n = atol(v);
    if (n < 1 || n > 65535) return "use a port from 1 to 65535";
    c.port = (uint16_t)n;
  } else if (strcmp(k, "username") == 0) {
    if (!setText(c.username, sizeof(c.username), v)) return "username too long";
  } else if (strcmp(k, "password") == 0) {
    if (!setText(c.password, sizeof(c.password), v)) return "password too long";
  } else if (strcmp(k, "secret") == 0) {
    // empty: the default
    if (!setText(c.secret, sizeof(c.secret), v[0] ? v : MQTT_BRIDGE_DEFAULT_SECRET)) return "use a bridge secret of up to 15 characters";
  } else if (strcmp(k, "delay") == 0) {
    const long n = atol(v);
    if (n < 0 || n > 10000) return "use a delay from 0 to 10000 ms";
    c.delay_ms = (uint16_t)n;
  } else if (strcmp(k, "source") == 0) {
    if (strcmp(v, "sent") == 0) c.source = MQTTBridgeConfig::kSourceSent;
    else if (strcmp(v, "heard") == 0) c.source = MQTTBridgeConfig::kSourceHeard;
    else return "source is sent or heard";
  } else if (strcmp(k, "toLora") == 0) c.to_lora = v[0] == '1';
  // other keys are ignored, so a newer page or file still works
  return nullptr;
}

// Applies "key=value" lines (the file, or a request's body) in `text`, which it changes.
const char* applyBridgeText(MQTTBridgeConfig& c, char* text) {
  char* save = nullptr;
  for (char* line = strtok_r(text, "\n", &save); line != nullptr; line = strtok_r(nullptr, "\n", &save)) {
    const size_t n = strlen(line);
    if (n > 0 && line[n - 1] == '\r') line[n - 1] = 0;
    char* eq = strchr(line, '=');
    if (eq == nullptr) continue;
    *eq = 0;
    const char* why = applyBridgeSetting(c, line, eq + 1);
    if (why != nullptr) return why;
  }
  return nullptr;
}

}  // namespace

void MyMesh::loadBridgeSettings() {
  MQTTBridgeConfig c;
  FILESYSTEM* fs = _store->getPrimaryFS();
  if (fs != nullptr && fs->exists(kBridgeFile)) {
    File f = fs->open(kBridgeFile, "r");
    if (f) {
      char text[kBridgeTextSize];
      const int n = f.read(reinterpret_cast<uint8_t*>(text), sizeof(text) - 1);
      f.close();
      text[n > 0 ? n : 0] = 0;
      MQTTBridgeConfig read = c;
      if (applyBridgeText(read, text) == nullptr) c = read;
    }
  }
  // The bridge carries on as it was set; its page starts hidden every time.
  farscape.setMqttPage(false);
  bridge.configure(c);
}

bool MyMesh::saveBridgeSettings() {
  FILESYSTEM* fs = _store->getPrimaryFS();
  if (fs == nullptr) return false;
  File f = fs->open(kBridgeFile, "w");
  if (!f) return false;
  const MQTTBridgeConfig& c = bridge.config();
  f.printf("enabled=%d\nhost=%s\nport=%u\nusername=%s\npassword=%s\nsecret=%s\ndelay=%u\nsource=%s\ntoLora=%d\n",
           c.enabled ? 1 : 0, c.host, (unsigned)c.port, c.username, c.password,
           c.secret, (unsigned)c.delay_ms, c.source == MQTTBridgeConfig::kSourceHeard ? "heard" : "sent",
           c.to_lora ? 1 : 0);
  f.close();
  return true;
}

void MyMesh::setBridgeUnlocked(bool on) {
  farscape.setMqttPage(on);  // not saved: hidden again after a restart, while the bridge carries on as set
}

bool MyMesh::handleBridgeApi(bool is_post, const char* op, const char* query, const char* body, size_t body_len,
                             char* reply, size_t reply_size, int* status) {
  Json j(reply, reply_size);
  *status = 200;

  if (is_post && strcmp(op, "mqtt-unlock") == 0) {
    // ?on=1 shows the /mqtt page (the web page's hidden switch, as the T-Deck's); ?on=0 hides it. The bridge isn't
    // changed, and the page is hidden again after a restart.
    char v[4];
    if (!queryValue(query, "on", v, sizeof(v))) {
      error(j, status, 400, "missing on");
      return true;
    }
    setBridgeUnlocked(v[0] == '1');
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "mqtt") != 0) return false;
  if (!farscape.isMqttPageOn()) {
    error(j, status, 404, "not found");
    return true;
  }

  if (is_post) {
    // body: "key=value" lines (enabled, host, port, username, password, secret, delay, source, toLora); keys left
    // out keep their value, and an empty secret is the default
    char text[FARSCAPE_BRIDGE_BODY_SIZE];
    if (body_len >= sizeof(text)) {
      error(j, status, 413, "too long");
      return true;
    }
    memcpy(text, body, body_len);
    text[body_len] = 0;
    MQTTBridgeConfig c = bridge.config();
    const char* why = applyBridgeText(c, text);
    if (why != nullptr) {
      error(j, status, 400, why);
      return true;
    }
    if (c.enabled && c.host[0] == 0) {
      error(j, status, 400, "set the broker's host first");
      return true;
    }
    bridge.configure(c);
    if (!saveBridgeSettings()) {
      error(j, status, 500, "couldn't save");
      return true;
    }
    j.raw("{\"ok\":true}");
    return true;
  }

  const MQTTBridgeConfig& c = bridge.config();
  j.raw("{");
  j.key("enabled"); j.boolean(c.enabled);
  j.raw(","); j.key("host"); j.str(c.host);
  j.raw(","); j.key("port"); j.u32(c.port);
  j.raw(","); j.key("username"); j.str(c.username);
  j.raw(","); j.key("password"); j.boolean(c.password[0] != 0);
  // empty while it's the default, so the page can leave it blank
  j.raw(","); j.key("secret"); j.str(strcmp(c.secret, MQTT_BRIDGE_DEFAULT_SECRET) == 0 ? "" : c.secret);
  j.raw(","); j.key("delay"); j.u32(c.delay_ms);
  j.raw(","); j.key("source"); j.str(c.source == MQTTBridgeConfig::kSourceHeard ? "heard" : "sent");
  j.raw(","); j.key("toLora"); j.boolean(c.to_lora);
  j.raw(","); j.key("repeat"); j.boolean(_prefs.isRepeatEn());
  j.raw(","); j.key("topic"); j.str(MQTTBridge::kTopic);
  j.raw(","); j.key("wifi"); j.boolean(farscape.isStationUp());
  j.raw(","); j.key("connected"); j.boolean(bridge.isConnected());
  j.raw(","); j.key("state"); j.str(bridge.stateText());
  j.raw(","); j.key("sent"); j.u32(bridge.sentCount());
  j.raw(","); j.key("received"); j.u32(bridge.receivedCount());
  j.raw(","); j.key("rejected"); j.u32(bridge.rejectedCount());
  j.raw("}");
  return true;
}
#endif

#endif
