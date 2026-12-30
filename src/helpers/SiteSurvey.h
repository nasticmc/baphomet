#pragma once

// LoRa site survey: measures the links between this radio and the repeaters in direct range, one reading at a time.
//
// A reading is a zero-hop discovery request, answered by every repeater that hears it, then a number of trace pings to
// each one that answered. Both report the SNR at each end, so a reading shows the link in both directions. With a
// target repeater set, a reading is pings to that one alone.
//
// Main loop only. Plain C++ behind SiteSurvey::Host, with native tests in test/test_site_survey.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

class SiteSurvey {
public:
  static constexpr unsigned kMaxNodes = 6;    // repeaters kept in one reading, the best heard
  static constexpr unsigned kMaxPings = 10;   // to each repeater
  static constexpr unsigned kKeySize = 8;     // public key prefix, as discovery replies carry
  static constexpr unsigned kLabelSize = 24;
  static constexpr int32_t kNoPosition = INT32_MIN;
  static constexpr int8_t kNoSnr = INT8_MIN;
  // MeshCore repeaters answer at most this many discovery requests in this time, so more would look like dead spots.
  static constexpr unsigned kDiscoverLimit = 4;
  static constexpr uint32_t kDiscoverPeriodMs = 121000;
  static constexpr uint32_t kSendWaitMs = 20000;  // for the radio to put a packet on the air
  static constexpr uint16_t kMinAutoSecs = 60;

  enum Grade : uint8_t { NoLink, Weak, Usable, Good };
  enum Phase : uint8_t { Idle, Discovering, Pinging };

  // One repeater in a reading, as saved. SNR in quarters of a dB, kNoSnr when never heard.
  struct Node {
    uint8_t key[kKeySize];
    uint8_t type;           // ADV_TYPE_*
    uint8_t sent, got;      // pings and answers
    int8_t outAvg, outMin;  // at the repeater, hearing this radio
    int8_t inAvg, inMin;    // at this radio, hearing the repeater
    int8_t reserved;
    int16_t rssi;           // dBm, average at this radio
  };

  // One reading, as saved: the layout is the file format.
  struct Point {
    uint8_t deleted;
    uint8_t nodeCount;
    uint8_t sf, cr;
    uint32_t time;          // UTC
    int32_t lat, lon;       // millionths of a degree, or kNoPosition
    uint32_t freqKhz, bwHz;
    int16_t noise;          // dBm
    int8_t txPower;
    uint8_t reserved;
    char label[kLabelSize];
    Node nodes[kMaxNodes];

    bool hasPosition() const { return lat != kNoPosition && lon != kNoPosition; }
  };

  struct Host {
    virtual bool sendDiscover(uint32_t tag) = 0;                    // false: could not be queued
    virtual bool sendPing(uint32_t tag, const uint8_t* key) = 0;    // onSent() follows when it is on the air
    virtual uint32_t discoverWindowMs() = 0;                        // how long answers can take
    virtual uint32_t pingTimeoutMs() = 0;
    virtual uint32_t randomTag() = 0;
    virtual void describe(Point& p) = 0;                            // time, position, radio settings, noise floor
    virtual bool save(const Point& p) = 0;
  };

  mutable unsigned saved = 0;  // readings in the log, kept by Host
  uint8_t pings = 5;
  uint16_t autoSecs = 0;    // take a reading this often; 0 off
  bool hasTarget = false;
  uint8_t target[kKeySize] = {};
  const char* error = "";   // why the last reading failed, "" if it didn't
  Point point = {};         // the reading in progress, else the last one taken since startup
  bool hasPoint = false;    // `point` holds a finished reading

  void begin(Host* host) { _host = host; }
  Phase phase() const { return _phase; }
  bool active() const { return _phase != Idle; }
  unsigned pingsDone() const { return _seq; }
  unsigned pingsTotal() const { return _phase == Pinging ? _targets * _pingsPer : 0; }

  // Seconds until another discovery would be answered, 0 now. Doesn't apply with a target set.
  unsigned waitSecs(uint32_t now) const {
    if (hasTarget || _discovers < kDiscoverLimit) return 0;
    const uint32_t since = now - _discoverAt[_discovers % kDiscoverLimit];  // the oldest of the last four
    return since >= kDiscoverPeriodMs ? 0 : (kDiscoverPeriodMs - since + 999) / 1000;
  }

  // Starts a reading. lat and lon: a position to use in place of the radio's GPS.
  bool start(uint32_t now, const char* label = "", int32_t lat = kNoPosition, int32_t lon = kNoPosition) {
    if (!_host || active()) return false;
    error = "";
    if (waitSecs(now)) { error = "Repeaters answer 4 discoveries in 2 minutes. Wait, or choose one repeater"; return false; }
    point = Point();
    hasPoint = false;
    point.lat = lat;
    point.lon = lon;
    copyLabel(point.label, label);
    _host->describe(point);
    for (Sum& s : _sum) s = Sum();
    _seq = 0;
    _answered = 0;
    _tag = _host->randomTag() & ~0xFFu;  // pings are _tag + 1 and up
    if (hasTarget) {
      Node& n = point.nodes[0];
      memcpy(n.key, target, kKeySize);
      n.type = 2;
      clearSignal(n);
      point.nodeCount = 1;
      startPings(now);
    } else {
      if (!_host->sendDiscover(_tag)) return fail("Radio busy");
      _discoverAt[_discovers % kDiscoverLimit] = now;
      _discovers = _discovers + 1 >= 2 * kDiscoverLimit ? _discovers + 1 - kDiscoverLimit : _discovers + 1;
      _phase = Discovering;
      _sent = false;
      _since = now;
    }
    return true;
  }

  // Stops the reading in progress, which is not saved, and automatic readings.
  void stop() {
    autoSecs = 0;
    if (active()) {
      _phase = Idle;
      point = Point();
    }
  }

  void setAuto(uint16_t secs, uint32_t now) {
    autoSecs = secs && secs < kMinAutoSecs ? kMinAutoSecs : secs;
    _nextAuto = now;
  }

  void loop(uint32_t now) {
    if (_phase == Idle) {
      if (autoSecs && int32_t(now - _nextAuto) >= 0 && !waitSecs(now)) {
        _nextAuto = now + autoSecs * 1000u;
        start(now, "Auto");
      }
      return;
    }
    if (!_sent) {
      if (now - _since >= kSendWaitMs) fail("Radio busy or transmit time used up");
      return;
    }
    if (_phase == Discovering) {
      if (now - _since >= _host->discoverWindowMs()) startPings(now);
    } else if (now - _since >= _host->pingTimeoutMs()) {
      nextPing(now);
    }
  }

  // A packet of ours went on the air, or could not be sent.
  void onSent(uint32_t tag, bool ok, uint32_t now) {
    if (!active() || _sent || tag != _tag + _seq) return;
    if (!ok) { fail("The radio could not transmit"); return; }
    _sent = true;
    _since = now;
    if (_phase == Pinging) ++point.nodes[_order[(_seq - 1) % _targets]].sent;
  }

  void onDiscovered(uint32_t tag, const uint8_t* key, uint8_t type, int snrOut4, int snrIn4, int rssi) {
    if (_phase != Discovering || tag != _tag) return;
    for (unsigned i = 0; i < point.nodeCount; ++i)
      if (!memcmp(point.nodes[i].key, key, kKeySize)) return;
    unsigned slot = point.nodeCount;
    if (slot == kMaxNodes) {  // full: replace the weakest if this one is better
      slot = 0;
      for (unsigned i = 1; i < kMaxNodes; ++i)
        if (worst(point.nodes[i]) < worst(point.nodes[slot])) slot = i;
      if ((snrOut4 < snrIn4 ? snrOut4 : snrIn4) <= worst(point.nodes[slot])) return;
    } else {
      ++point.nodeCount;
    }
    Node& n = point.nodes[slot];
    n = Node();
    memcpy(n.key, key, kKeySize);
    n.type = type;
    clearSignal(n);
    _sum[slot] = Sum();
    sample(slot, snrOut4, snrIn4, rssi);
  }

  void onPong(uint32_t tag, int snrOut4, int snrIn4, int rssi) {
    const uint32_t seq = tag - _tag;
    if (_phase != Pinging || seq == 0 || seq > _seq) return;
    const uint64_t bit = 1ull << (seq - 1);
    if (_answered & bit) return;
    if (seq == _seq && !_sent) return;
    _answered |= bit;
    const unsigned slot = _order[(seq - 1) % _targets];
    ++point.nodes[slot].got;  // a late answer still counts for the ping it answers
    sample(slot, snrOut4, snrIn4, rssi);
    if (seq == _seq) _pongNext = true;
  }

  // The next ping can follow straight after an answer. Separate from onPong, which runs inside packet handling.
  void afterReceive(uint32_t now) {
    if (_pongNext && _phase == Pinging) nextPing(now);
    _pongNext = false;
  }

  // The weakest SNR LoRa can decode at a spreading factor, in quarters of a dB.
  static int floor4(unsigned sf) {
    return sf <= 5 ? -10 : sf >= 12 ? -80 : -10 * (int(sf) - 4);
  }
  // How far the weaker direction's average is above that, in quarters of a dB.
  static int margin4(const Node& n, unsigned sf) {
    if (n.outAvg == kNoSnr || n.inAvg == kNoSnr) return -128;
    return worst(n) - floor4(sf);
  }
  static Grade grade(const Node& n, unsigned sf) {
    if (n.outAvg == kNoSnr) return NoLink;
    const int margin = margin4(n, sf);
    Grade g = margin >= 40 ? Good : margin >= 20 ? Usable : Weak;
    if (n.sent >= 3) {
      if (n.got * 2 < n.sent) return Weak;
      if (n.got * 10 < n.sent * 9 && g == Good) g = Usable;
    }
    return g;
  }
  // The index of a reading's best link, or -1.
  static int best(const Point& p) {
    int found = -1;
    for (int i = 0; i < p.nodeCount; ++i) {
      if (found < 0) { found = i; continue; }
      const Node &a = p.nodes[i], &b = p.nodes[found];
      const int ga = grade(a, p.sf), gb = grade(b, p.sf);
      if (ga > gb || (ga == gb && margin4(a, p.sf) > margin4(b, p.sf))) found = i;
    }
    return found;
  }
  static Grade grade(const Point& p) {
    const int i = best(p);
    return i < 0 ? NoLink : grade(p.nodes[i], p.sf);
  }
  static const char* gradeName(Grade g) {
    return g == Good ? "Good" : g == Usable ? "Usable" : g == Weak ? "Weak" : "No link";
  }

  // Copies as much of `src` as fits without splitting a UTF-8 character, and leaves out control characters.
  static void copyLabel(char (&dst)[kLabelSize], const char* src, size_t len = SIZE_MAX) {
    size_t n = 0, whole = 0;
    size_t i = 0;
    for (; i < len && src[i]; ++i) {
      if ((unsigned char)src[i] < 0x20 || src[i] == 0x7F) continue;
      if ((src[i] & 0xC0) != 0x80) whole = n;  // a character starts here
      if (n == kLabelSize - 1) { n = whole; break; }
      dst[n++] = src[i];
    }
    memset(dst + n, 0, kLabelSize - n);
  }

  // Reads "-33.8568, 151.2153" (a comma, a space or both between them) as millionths of a degree.
  static bool parsePosition(const char* s, int32_t& lat, int32_t& lon) {
    int32_t a, b;
    s = parseDegrees(s, 90, a);
    if (!s) return false;
    const char* sep = s;
    while (*s == ' ' || *s == ',') ++s;
    if (s == sep) return false;
    s = parseDegrees(s, 180, b);
    if (!s) return false;
    while (*s == ' ') ++s;
    if (*s) return false;
    lat = a;
    lon = b;
    return true;
  }

private:
  struct Sum { int32_t out = 0, in = 0, rssi = 0; uint8_t n = 0; };

  static int worst(const Node& n) { return n.outAvg < n.inAvg ? n.outAvg : n.inAvg; }
  static void clearSignal(Node& n) { n.outAvg = n.outMin = n.inAvg = n.inMin = kNoSnr; }
  static int8_t clamp(int v) { return v < -127 ? -127 : v > 127 ? 127 : v; }

  static const char* parseDegrees(const char* s, int limit, int32_t& out) {
    while (*s == ' ') ++s;
    const bool neg = *s == '-';
    if (*s == '-' || *s == '+') ++s;
    if (*s < '0' || *s > '9') return nullptr;
    int32_t whole = 0, frac = 0;
    for (; *s >= '0' && *s <= '9'; ++s)
      if ((whole = whole * 10 + (*s - '0')) > limit) return nullptr;
    int32_t scale = 100000;
    if (*s == '.')
      for (++s; *s >= '0' && *s <= '9'; ++s, scale /= 10) frac += (*s - '0') * scale;
    out = whole * 1000000 + frac;
    if (out > limit * 1000000) return nullptr;
    if (neg) out = -out;
    return s;
  }

  void sample(unsigned slot, int out, int in, int rssi) {
    Node& n = point.nodes[slot];
    Sum& s = _sum[slot];
    s.out += out;
    s.in += in;
    s.rssi += rssi;
    ++s.n;
    if (s.n == 1 || out < n.outMin) n.outMin = clamp(out);
    if (s.n == 1 || in < n.inMin) n.inMin = clamp(in);
    n.outAvg = clamp(s.out / s.n);
    n.inAvg = clamp(s.in / s.n);
    n.rssi = s.rssi / s.n;
  }

  void startPings(uint32_t now) {
    _phase = Pinging;
    _pingsPer = pings > kMaxPings ? kMaxPings : pings;
    if (hasTarget && !_pingsPer) _pingsPer = 1;
    _targets = 0;
    // Only repeaters and room servers pass a trace on.
    for (unsigned i = 0; i < point.nodeCount; ++i)
      if (point.nodes[i].type == 2 || point.nodes[i].type == 3) _order[_targets++] = i;
    _pongNext = false;
    nextPing(now);
  }

  void nextPing(uint32_t now) {
    _pongNext = false;
    if (_seq >= _targets * _pingsPer) { finish(); return; }
    ++_seq;
    _sent = false;
    _since = now;
    if (!_host->sendPing(_tag + _seq, point.nodes[_order[(_seq - 1) % _targets]].key)) fail("Radio busy");
  }

  void finish() {
    _phase = Idle;
    hasPoint = true;
    if (!_host->save(point)) {
      autoSecs = 0;
      error = "Not saved: the survey log is full. Export it, then clear it";
    }
  }

  bool fail(const char* why) {
    _phase = Idle;
    point = Point();
    error = why;
    return false;
  }

  Host* _host = nullptr;
  Phase _phase = Idle;
  bool _sent = false, _pongNext = false;
  uint32_t _tag = 0, _since = 0, _nextAuto = 0;
  uint32_t _discoverAt[kDiscoverLimit] = {};
  unsigned _discovers = 0;  // counts to 2 * kDiscoverLimit - 1, then back by kDiscoverLimit
  unsigned _seq = 0, _targets = 0, _pingsPer = 0;
  uint8_t _order[kMaxNodes] = {};
  uint64_t _answered = 0;
  Sum _sum[kMaxNodes];
};

extern SiteSurvey survey;

static_assert(sizeof(SiteSurvey::Node) == 18, "saved in flash");
static_assert(sizeof(SiteSurvey::Point) == 160, "saved in flash");
static_assert(SiteSurvey::kMaxNodes * SiteSurvey::kMaxPings <= 64, "_answered has a bit for each ping");
