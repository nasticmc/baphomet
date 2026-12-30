// The site survey's log, and the packets behind a reading (helpers/SiteSurvey.h).

#if defined(FARSCAPE_WEB)

#include "MyMesh.h"
#include "SurveyLog.h"

#include <SPIFFS.h>

SiteSurvey survey;
SurveyLog survey_log;

namespace {

const char* const kSurveyFile = "/survey";
constexpr size_t kFlashReserve = 24 * 1024;  // left for contacts, settings and the file system's own needs
constexpr uint8_t kCtlDiscoverRequest = 0x80;
constexpr uint8_t kCtlDiscoverReply = 0x90;
constexpr uint32_t kGpsFreshSecs = 60;

struct Header {
  char magic[4];
  uint8_t pings;
  uint8_t has_target;
  uint8_t reserved[2];
  uint8_t target[SiteSurvey::kKeySize];
};
constexpr char kMagic[4] = {'S', 'V', 'Y', '1'};

size_t offsetOf(unsigned index) { return sizeof(Header) + index * sizeof(SiteSurvey::Point); }

Header headerFor(const SiteSurvey& s) {
  Header h = {};
  memcpy(h.magic, kMagic, sizeof(h.magic));
  h.pings = s.pings;
  h.has_target = s.hasTarget;
  memcpy(h.target, s.target, sizeof(h.target));
  return h;
}

uint32_t clampMs(uint32_t v, uint32_t low, uint32_t high) { return v < low ? low : v > high ? high : v; }

class SurveyHost : public SiteSurvey::Host {
  // Requests and answers are all about 16 bytes.
  uint32_t airtime() const { return radio_driver.getEstAirtimeFor(16); }

public:
  bool sendDiscover(uint32_t tag) override {
    uint8_t cmd[6] = {kCtlDiscoverRequest | 1, 0xFF};  // answers with a key prefix, from every type of node
    memcpy(&cmd[2], &tag, 4);
    mesh::Packet* pkt = the_mesh.createControlData(cmd, sizeof(cmd));
    if (pkt) the_mesh.sendZeroHop(pkt);
    return pkt != nullptr;
  }
  bool sendPing(uint32_t tag, const uint8_t* key) override {
    mesh::Packet* pkt = the_mesh.createTrace(tag, 0, 2);  // 2: the path is 4-byte hashes
    if (pkt) the_mesh.sendDirect(pkt, key, 4);
    return pkt != nullptr;
  }
  // Repeaters spread their discovery answers over several times their airtime, and a trace over fewer.
  uint32_t discoverWindowMs() override { return clampMs(14 * airtime() + 1500, 4000, 40000); }
  uint32_t pingTimeoutMs() override { return clampMs(8 * airtime() + 1000, 2000, 25000); }
  uint32_t randomTag() override { return esp_random(); }
  void describe(SiteSurvey::Point& p) override {
    const NodePrefs& prefs = *the_mesh.getNodePrefs();
    p.time = the_mesh.getRTCClock()->getCurrentTime();
    p.freqKhz = lroundf(prefs.freq * 1000);
    p.bwHz = lroundf(prefs.bw * 1000);
    p.sf = prefs.sf;
    p.cr = prefs.cr;
    p.txPower = prefs.tx_power_dbm;
    p.noise = radio_driver.getNoiseFloor();
    LocationProvider* gps = sensors.getLocationProvider();
    if (!p.hasPosition() && gps && gps->getLastFixAge() <= kGpsFreshSecs) {
      const auto fix = gps->getLastFix();
      p.lat = fix.latitude;
      p.lon = fix.longitude;
    }
  }
  bool save(const SiteSurvey::Point& p) override { return survey_log.append(p); }
} survey_host;

}  // namespace

bool SurveyLog::create(const SiteSurvey& s) {
  if (!_fs) return false;
  File f = _fs->open(kSurveyFile, "w");
  if (!f) return false;
  const Header h = headerFor(s);
  const bool ok = f.write(reinterpret_cast<const uint8_t*>(&h), sizeof(h)) == sizeof(h);
  f.close();
  _count = 0;
  s.saved = 0;
  return ok;
}

bool SurveyLog::writeAt(size_t offset, const void* data, size_t len) {
  if (!_fs || (!_fs->exists(kSurveyFile) && !create(*_survey))) return false;
  File f = _fs->open(kSurveyFile, "r+");
  if (!f) return false;
  const bool ok = f.seek(offset) && f.write(static_cast<const uint8_t*>(data), len) == len;
  f.close();
  return ok;
}

void SurveyLog::begin(fs::FS* fs, SiteSurvey& s) {
  _fs = fs;
  _survey = &s;
  _epoch = esp_random();  // so a browser doesn't mistake another log, after a restart, for the one it has
  if (!_fs->exists(kSurveyFile)) return;
  File f = _fs->open(kSurveyFile, "r");
  Header h = {};
  const bool ok = f && f.read(reinterpret_cast<uint8_t*>(&h), sizeof(h)) == sizeof(h) &&
                  !memcmp(h.magic, kMagic, sizeof(kMagic));
  const size_t size = f ? f.size() : 0;
  f.close();
  if (!ok) {
    _fs->remove(kSurveyFile);  // cut short while being created
    return;
  }
  s.pings = h.pings <= SiteSurvey::kMaxPings ? h.pings : 5;
  s.hasTarget = h.has_target == 1;
  memcpy(s.target, h.target, sizeof(s.target));
  // A record cut short by a power loss is left out, and the next one goes over it.
  _count = (size - sizeof(Header)) / sizeof(SiteSurvey::Point);
  if (_count > kMaxPoints) _count = kMaxPoints;
  s.saved = _count;
}

bool SurveyLog::isFull() const {
  if (_count >= kMaxPoints) return true;
  const size_t total = SPIFFS.totalBytes(), used = SPIFFS.usedBytes();
  return total < used + sizeof(SiteSurvey::Point) + kFlashReserve;
}

bool SurveyLog::append(const SiteSurvey::Point& p) {
  if (isFull() || !writeAt(offsetOf(_count), &p, sizeof(p))) return false;
  _survey->saved = ++_count;
  return true;
}

bool SurveyLog::read(unsigned index, SiteSurvey::Point& p) const {
  if (!_fs || index >= _count) return false;
  File f = _fs->open(kSurveyFile, "r");
  const bool ok = f && f.seek(offsetOf(index)) && f.read(reinterpret_cast<uint8_t*>(&p), sizeof(p)) == sizeof(p);
  f.close();
  if (!ok || p.nodeCount > SiteSurvey::kMaxNodes) return false;
  p.label[sizeof(p.label) - 1] = 0;
  return true;
}

bool SurveyLog::rewrite(unsigned index, const SiteSurvey::Point& p) {
  if (index >= _count || !writeAt(offsetOf(index), &p, sizeof(p))) return false;
  ++_epoch;
  return true;
}

bool SurveyLog::clear() {
  ++_epoch;
  return create(*_survey);
}

bool SurveyLog::saveSettings(const SiteSurvey& s) {
  const Header h = headerFor(s);
  return writeAt(0, &h, sizeof(h));
}

void MyMesh::beginSurvey() {
  survey_log.begin(&SPIFFS, survey);
  survey.begin(&survey_host);
}

// A packet of ours left the radio, or failed to: the survey times its answers from here.
void MyMesh::surveySent(const mesh::Packet* pkt, bool ok) {
  if (!survey.active()) return;
  uint32_t tag;
  if (pkt->getPayloadType() == PAYLOAD_TYPE_TRACE && pkt->payload_len >= 9) {
    memcpy(&tag, pkt->payload, 4);
  } else if (pkt->getPayloadType() == PAYLOAD_TYPE_CONTROL && pkt->payload_len == 6 &&
             (pkt->payload[0] & 0xF0) == kCtlDiscoverRequest) {
    memcpy(&tag, &pkt->payload[2], 4);
  } else {
    return;
  }
  survey.onSent(tag, ok, millis());
}

void MyMesh::surveyControl(const mesh::Packet* pkt) {
  if (pkt->payload_len < 6 + SiteSurvey::kKeySize || (pkt->payload[0] & 0xF0) != kCtlDiscoverReply) return;
  uint32_t tag;
  memcpy(&tag, &pkt->payload[2], 4);
  survey.onDiscovered(tag, &pkt->payload[6], pkt->payload[0] & 0x0F, (int8_t)pkt->payload[1], lroundf(pkt->getSNR() * 4),
                      diagnostics.lastRssi);
}

void MyMesh::surveyTrace(const mesh::Packet* pkt, uint32_t tag, const uint8_t* path_snrs) {
  if (pkt->path_len != 1) return;  // our pings pass one repeater
  survey.onPong(tag, (int8_t)path_snrs[0], lroundf(pkt->getSNR() * 4), diagnostics.lastRssi);
}

#endif
