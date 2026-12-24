#pragma once
#include "dx/PetColour.h"
#include "Animals.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// All calls run on the radio loop. Only Save survives reboot.
struct SerenityPet {
  struct Legacy {
    uint32_t version = 1, id = 0, age = 0, events = 0;
    uint8_t enabled = 0, hosting = 0, colour = 0, food = 75, happy = 75, dirt = 0;
  };
  struct Traits {
    uint8_t body = 6, scales = 6, eyes = 6;
    bool valid() const { return PetColour::valid(body) && PetColour::valid(scales) && PetColour::valid(eyes); }
  } guestTraits;
  struct SaveV2 : Legacy {
    uint32_t generation = 1;
    Traits traits, egg;
    uint8_t pending = 0;
  };
  struct SaveV3 : SaveV2 {
    uint16_t species = animals::first;
  };
  struct Receipt {
    uint8_t owner[32] = {};
    uint32_t a = 0, b = 0, id = 0, generation = 0;
    Traits genes;
    bool matches(const uint8_t* key, uint32_t x, uint32_t y) const {
      return a == x && b == y && !memcmp(owner,key,32);
    }
  };
  struct Save : SaveV3 {
    Receipt receipt;
    uint32_t mealMs = 0, rewardMs = 0, wasteMs = 0;
    uint8_t awakeMinutes = 0, depth = 1;
    Save() { version = 4; happy = 80; }
    bool valid() const {
      return version == 4 && mealMs <= 3600000 && rewardMs <= 21600000 && wasteMs <= 90000 &&
             awakeMinutes < 30 && depth <= 1 && receipt.genes.valid() && animals::known(species) && id && colour < 6 && traits.valid() && egg.valid() && pending <= 1 &&
             generation && food <= 100 && happy <= 100 && dirt <= 5;
    }
  } s;
  enum Adoption { Idle, Probing, Choosing, Saving } adoption = Idle;
  Receipt offer;
  uint32_t adoptAt = 0, nextProbe = 0;
  unsigned probes = 0;
  bool atHome() const { return s.enabled && phase == Home && visitor != Reserved && visitor != Present && !s.pending; }
  bool beginAdoption(const uint8_t* key, uint32_t now, uint32_t a, uint32_t b) {
    if (!canChange() || !key) return false;
    offer = Receipt{};
    memcpy(offer.owner,key,32);
    offer.a = a;
    offer.b = b;
    adoptAt = nextProbe = now;
    probes = 0;
    adoption = Probing;
    result = "Checking aquarium";
    return true;
  }
  bool cancelAdoption() {
    if (adoption != Probing && adoption != Choosing) return false;
    adoption = Idle;
    result = "Adoption closed";
    return true;
  }
  // Keep an unavailable species in NVS so switching editions is reversible.
  unsigned species() const { return animals::available(s.species) ? s.species : animals::first; }
  unsigned guestAnimal() const { return animals::available(guestSpecies) ? guestSpecies : 0; }
  bool canChange() const {
    return atHome() && adoption == Idle;
  }
  bool selectAnimal(unsigned choice, uint32_t sample) {
    if (!canChange() || animals::edition == 4) return false;
    if (choice >= animals::mystery && animals::edition &&
        choice != animals::mystery + animals::edition - 1) return false;
    unsigned id = animals::choose(choice, sample);
    if (!animals::available(id)) return false;
    s.species = id;
    dirty = true;
    return true;
  }
  uint32_t guestSpecies = 0;
  // Body 6 means use the selected legacy palette on a locally created pet.
  uint8_t body() const { return s.traits.body == 6 ? s.colour : s.traits.body; }
  void changeColour(int direction = 1) {
    s.colour = (s.colour + 6 + direction) % 6;
    s.traits.body = 6;
    dirty = true;
  }
  static const char* pigmentName(unsigned value) {
    static const char* const names[] = {"Coral","Tangerine","Gold","Mint","Lagoon","Orchid","Default"};
    return value <= 6 ? names[value] : "Custom hue";
  }
  void cycleDetail(bool eyes) {
    auto& value = eyes ? s.traits.eyes : s.traits.scales;
    value = value >= 6 ? 0 : value+1;
    dirty = true;
  }
  void randomColours(uint32_t sample) {
    s.traits.body = 8 + sample%240;
    s.traits.scales = 8 + (sample/240)%240;
    s.traits.eyes = 8 + (sample/57600)%240;
    s.colour = PetColour::fallback(s.traits.body);
    dirty = true;
  }
  bool canBreed() const {
    return s.enabled && !s.pending && phase == Home && visitor == Present && !returning &&
           animals::available(s.species) && guestSpecies == s.species && stage() >= 2 && guestStage >= 2 && host.id != s.id;
  }
  bool breed(uint32_t sample) {
    if (!canBreed()) return false;
    s.egg.body = PetColour::inherit(body(), guestTraits.body, sample & 255);
    s.egg.scales = PetColour::inherit(s.traits.scales, guestTraits.scales, (sample >> 8) & 255);
    s.egg.eyes = PetColour::inherit(s.traits.eyes, guestTraits.eyes, (sample >> 16) & 255);
    s.pending = 1;
    dirty = true;
    return true;
  }
  bool canHatch() const {
    return s.enabled && s.pending && phase == Home && visitor != Present && visitor != Reserved;
  }
  bool hatch(uint32_t id, uint32_t now) {
    if (!canHatch() || !id || id == s.id) return false;
    s.traits = s.egg;
    uint8_t palette = PetColour::fallback(s.traits.body);
    s.colour = palette < 6 ? palette : 4;
    s.id = id;
    ++s.generation;
    s.pending = s.dirt = 0;
    s.age = s.events = 0;
    resetCare(now);
    result = "Home";
    minute = now;
    dirty = true;
    return true;
  }
  struct Trip {
    uint8_t key[32] = {};
    uint32_t tx = 0, id = 0;
    bool matches(const uint8_t* who, uint32_t t, uint32_t f) const {
      return tx == t && id == f && !memcmp(who, key, 32);
    }
    void set(const uint8_t* who, uint32_t t, uint32_t f) {
      memcpy(key, who, 32);
      tx = t;
      id = f;
    }
  } dest, host;
  enum Phase { Home, Request, Commit, Away, Recall, Uncertain } phase = Home;
  enum Visitor { Empty, Reserved, Present, Returned } visitor = Empty;
  uint32_t due = 0, expiry = 0, minute = 0, lastReply = 0;
  unsigned attempts = 0, guestStage = 0, guestColour = 0;
  struct Delivery {
    bool queued;
    uint32_t ack, timeout;
    bool tracked;
    Delivery(bool sent, uint32_t hash, uint32_t ms, bool hasAck = true)
        : queued(sent), ack(hash), timeout(ms), tracked(hasAck) {}
  };
  // The slot (including completed or cancelled identity) lasts until replacement.
  bool returning = false, cancelled = false, arrivedAck = false;
  unsigned returnAttempts = 0, arrivalAttempts = 0, ackCount = 0;
  uint32_t guestDue = 0, hashes[4] = {}, deadline = 0;
  char frame[96] = {};
  bool sleeping = false, dirty = false;
  char name[24] = "Serenity", guest[24] = {};
  const char* result = "Home";
#ifdef PET_COLOR
  static constexpr char mode = 'C';
#else
  static constexpr char mode = 'M';
#endif
  unsigned stage() const { return s.age < 60 ? 0 : s.age < 360 ? 1 : s.age < 4320 ? 2 : 3; }
  const char* life() const {
    return s.age < 5      ? "Egg"
           : stage() == 0 ? (species() ? "Baby" : "Fry")
           : stage() == 1 ? "Young"
           : stage() == 2 ? "Adult"
                          : "Elder";
  }
  bool visible() const { return phase == Home || phase == Request; }
  uint32_t careClock = 0;
  unsigned card = 0, round = 0, wins = 0;
  bool correct = false;
  void resetCare(uint32_t now) {
    s.mealMs = s.wasteMs = s.awakeMinutes = 0;
    s.happy = 80;
    s.food = 75;
    card = round = wins = 0;
    careClock = minute = now;
  }
  void reward(unsigned points) {
    s.happy = s.happy + points > 100 ? 100 : s.happy + points;
    dirty = true;
  }
  bool play(int direction, uint32_t sample) {
    if (!s.enabled || s.age < 5 || sleeping || phase != Home || adoption != Idle) return false;
    if (!direction) {
      if (card && round < 5) return false;
      round = wins = 0;
      card = 1 + sample%9;
    } else {
      if (!card || round >= 5) return false;
      unsigned next = 1 + sample%8;
      if (next >= card) ++next;
      correct = (direction > 0) == (next > card);
      if (correct) { ++wins; reward(1); }
      card = next;
      ++round;
    }
    return true;
  }
  bool playing() const { return card && round<5; }
  const char* score() const {
    static char line[32];
    if (!card) return "Five guesses";
    if (round == 5) snprintf(line,sizeof line,"%u/5 Last %u",wins,card);
    else snprintf(line,sizeof line,"Card %u  Won %u/%u",card,wins,round);
    return line;
  }
  void clean() {
    if (s.dirt) { s.dirt = 0; reward(3); }
  }
  void feed() {
    if (sleeping || !visible() || s.age < 5) return;
    s.food = s.food > 80 ? 100 : s.food + 20;
    dirty = true;
    if (!s.mealMs) {
      reward(3);
      s.mealMs = 3600000;
      s.wasteMs = 30000 + ((s.id ^ careClock ^ s.events)%60001);
    }
  }
  void activity() {
    if (s.enabled && ++s.events % 10 == 0 && !s.mealMs) feed();
  }
  // Care uses elapsed time. Never defer a transfer or a pending save.
  bool serviceDue(uint32_t now) const {
    if (dirty || now-careClock >= 1000) return true;
    if (!s.enabled) return false;
    if (adoption == Saving || (adoption == Probing && probes < 4 && int32_t(now-nextProbe) >= 0)) return true;
    if (visitor == Reserved && int32_t(now-expiry) >= 0) return true;
    if (visitor == Present && int32_t(now-guestDue) >= 0 &&
        (returning ? returnAttempts < 4 : !arrivedAck && arrivalAttempts < 4)) return true;
    return (phase == Request || phase == Commit || phase == Recall) &&
           (int32_t(now-due) >= 0 || int32_t(now-deadline) >= 0);
  }
  void tick(uint32_t now, uint32_t utc, int offset) {
    auto asleep = [&](uint32_t secondsAgo) {
      if (utc < 1735689600UL) return false;
      unsigned hour = ((utc - secondsAgo + offset*60) / 3600) % 24;
      return hour >= 21 || hour < 7;
    };
    sleeping = asleep(0);
    uint32_t elapsed = now - careClock;
    careClock = now;
    if (!s.enabled) { minute = now; return; }
    auto reduce = [&](uint32_t& timer) { timer = timer > elapsed ? timer-elapsed : 0; };
    reduce(s.mealMs);
    reduce(s.rewardMs);
    uint32_t beforeWaste = s.wasteMs;
    auto drop = [&]() {
      if (s.dirt < 3) ++s.dirt;
      beforeWaste = s.wasteMs = 0;
      dirty = true;
    };
    while (now - minute >= 60000) {
      minute += 60000;
      if (beforeWaste && elapsed >= beforeWaste && now-minute <= elapsed-beforeWaste) drop();
      bool awake = !asleep((now-minute)/1000+1);
      if (awake && s.age >= 5 && ++s.awakeMinutes == 30) {
        s.awakeMinutes = 0;
        unsigned loss = 1 + (s.dirt < 3 ? s.dirt : 3);
        s.happy = s.happy > loss ? s.happy-loss : 0;
        dirty = true;
      }
      ++s.age;
      if (s.age%15 == 0 && awake && s.food) --s.food;
      if (s.age%5 == 0) dirty = true;
    }
    if (beforeWaste && elapsed >= beforeWaste) drop();
    else reduce(s.wasteMs);
    expire(now);
  }
  void setName(const char* node) {
    size_t length = strnlen(node, sizeof(name) - 1);
    while (length && ((unsigned char)node[length] & 0xc0) == 0x80) --length;
    memcpy(name, node, length);
    name[length] = 0;
    for (char* p = name; *p; p++)
      if (*p == '|' || (unsigned char)*p < 32) *p = '_';
    if (!name[0]) strcpy(name, "Serenity");
  }
  void expire(uint32_t now) {
    if (adoption != Idle && (now-adoptAt >= 120000 || !atHome())) cancelAdoption();
    if (visitor == Reserved && int32_t(now - expiry) >= 0) {
      cancelled = true;
      visitor = Returned;
    }
  }
  void beginPhase(Phase next, uint32_t now, const char* status) {
    phase = next;
    due = now;
    deadline = now + 120000;
    attempts = 0;
    result = status;
  }
  void start(const uint8_t* key, uint32_t tx, uint32_t now) {
    if (phase != Home || adoption != Idle) return;
    dest.set(key, tx, s.id);
    snprintf(frame, sizeof frame, "LFG1|REQ|%u|%u|%u|%s", tx, s.id, stage(), name);
    beginPhase(Request, now, "Requesting");
  }
  void recall(uint32_t now) {
    if (phase == Home || phase == Recall) return;
    snprintf(frame, sizeof frame, "LFG1|RECALL|%u|%u", dest.tx, dest.id);
    beginPhase(Recall, now, "Recalling");
  }
  bool returnPending(uint32_t now) const {
    return returning && (returnAttempts < 4 || int32_t(now - guestDue) < 0);
  }
  bool returnGuest(uint32_t now) {
    if (visitor != Present || returnPending(now)) return false;
    returning = true;
    guestDue = now;
    returnAttempts = ackCount = 0;
    return true;
  }
  bool acknowledge(uint32_t hash) {
    if (visitor != Present) return false;
    for (unsigned i = 0; i < ackCount; ++i) {
      if (hashes[i] != hash) continue;
      if (returning) {
        visitor = Returned;
        returning = false;
      } else {
        arrivedAck = true;
      }
      ackCount = 0;
      return true;
    }
    return false;
  }
  // Keep simple void send callbacks usable for legacy transports without ACK reporting.
  template <class Send>
  static auto transmit(Send& send, const uint8_t* key, const char* msg, int)
      -> decltype(Delivery(send(key, msg))) {
    return send(key, msg);
  }
  template <class Send>
  static Delivery transmit(Send& send, const uint8_t* key, const char* msg, long) {
    send(key, msg);
    return {true, 0, 0, false};
  }
  static uint32_t delayFor(unsigned attempt, uint32_t timeout) {
    uint32_t delay = attempt < 4 ? 10000UL << (attempt - 1) : 60000UL;
    uint32_t route = timeout > 59000 ? 120000 : 2 * timeout + 2000;
    return route > delay ? route : delay;
  }
  template <class Send>
  void pollGuest(uint32_t now, Send& send) {
    if (visitor != Present || (!returning && arrivedAck) || int32_t(now - guestDue) < 0) return;
    unsigned& count = returning ? returnAttempts : arrivalAttempts;
    if (count >= 4) return;
    char msg[64];
    snprintf(msg, sizeof msg, "LFG1|%s|%u|%u%s", returning ? "RETURN" : "ARRIVED", host.tx, host.id,
             returning ? (mode == 'C' ? "|C" : "|M") : "");
    Delivery d = transmit(send, host.key, msg, 0);
    if (d.queued && d.tracked) hashes[ackCount++] = d.ack;
    guestDue = now + delayFor(++count, d.timeout);
  }
  template <class Send>
  void poll(uint32_t now, Send send) {
    expire(now);
    pollGuest(now, send);
    if (adoption == Probing && probes < 4 && int32_t(now-nextProbe) >= 0) {
      char msg[48];
      snprintf(msg,sizeof msg,"LEG1|HELLO|%u|%u|H1",offer.a,offer.b);
      auto tx = transmit(send,offer.owner,msg,0);
      ++probes;
      nextProbe = now + (tx.timeout < 5000 ? 5000 : tx.timeout > 60000 ? 60000 : tx.timeout);
    }
    if (phase != Request && phase != Commit && phase != Recall) return;
    if (int32_t(now - deadline) >= 0 || (attempts >= 4 && int32_t(now - due) >= 0)) {
      if (phase == Request || (phase == Commit && !attempts)) {
        phase = Home;
        result = "No reply";
      } else {
        phase = Uncertain;
        result = "Unconfirmed - retry recall";
      }
      return;
    }
    if (int32_t(now - due) < 0) return;
    Delivery d = transmit(send, dest.key, frame, 0);
    due = now + (d.queued ? delayFor(++attempts, d.timeout) : 10000);
  }
  static bool number(const char* p, uint32_t& out) {
    if (!p || !*p) return false;
    out = 0;
    for (; *p; p++) {
      unsigned d = *p - '0';
      if (d > 9 || out > (UINT32_MAX - d) / 10) return false;
      out = 10 * out + d;
    }
    return true;
  }
  template<class Send>
  void saved(Send& send) const {
    char msg[56];
    const auto& r = s.receipt;
    snprintf(msg,sizeof msg,"LEG1|SAVED|%u|%u|%u",r.a,r.b,r.id);
    send(r.owner,msg);
  }

  // One NVS blob commits the new generation and its replay receipt atomically.
  // Never ACK an unverified write. Until verified, only retry this same offer.
  template<class Store, class Send>
  bool finishAdoption(Store& store, uint32_t now, Send send) {
    if (adoption != Saving || int32_t(now-nextProbe) < 0) return false;
    nextProbe = now+5000;
    Save next;
    next.receipt = offer;
    next.species = s.species;
    next.enabled = 1;
    next.hosting = s.hosting;
    next.depth = s.depth;
    next.id = offer.id;
    next.generation = offer.generation;
    next.traits = offer.genes;
    next.colour = next.traits.body == 6 ? 4 : PetColour::fallback(next.traits.body);
    next.rewardMs = s.rewardMs;
    Save verify;
    if (store.putBytes("state",&next,sizeof next) != sizeof next ||
        store.getBytes("state",&verify,sizeof verify) != sizeof verify ||
        memcmp(&next,&verify,sizeof next) || !verify.valid()) return false;
    s = verify;
    resetCare(now);
    dirty = false;
    adoption = Idle;
    result = "Egg adopted";
    saved(send);
    return true;
  }
  template<class Send>
  void receiveEgg(const uint8_t* key, char** f, unsigned n, uint32_t a, uint32_t b, uint32_t now, Send& send) {
    bool selected = offer.matches(key,a,b);
    if (n == 5 && !strcmp(f[1],"READY") && !strcmp(f[4],"H1") && selected && adoption == Probing && probes) {
      adoption = Choosing;
      result = "Choose egg in app";
      return;
    }
    uint32_t id,generation,x,y,z;
    if (n != 10 || strcmp(f[1],"EGG") || strcmp(f[6],"H1") ||
        !number(f[4],id) || !id || !number(f[5],generation) || !generation || generation>65535 ||
        !number(f[7],x) || !number(f[8],y) || !number(f[9],z) ||
        !PetColour::valid(x) || !PetColour::valid(y) || !PetColour::valid(z)) return;
    auto& r = s.receipt;
    if (r.id && r.matches(key,a,b)) {
      if (r.id == id && r.generation == generation && r.genes.body == x && r.genes.scales == y && r.genes.eyes == z)
        saved(send);
      return;
    }
    if (adoption != Choosing || !selected || !atHome()) return;
    offer.id = id;
    offer.generation = generation;
    offer.genes.body = x;
    offer.genes.scales = y;
    offer.genes.eyes = z;
    adoption = Saving;
    nextProbe = now;
    result = "Saving egg";
  }
  template <class Send>
  bool receive(const uint8_t* key, const char* msg, uint32_t now, Send send) {
    if (!msg || strlen(msg) >= 160) return false;
    bool leg = !strncmp(msg,"LEG1|",5);
    if (!leg && (!s.enabled || strncmp(msg,"LFG1|",5))) return false;
    expire(now);
    char b[160];
    strcpy(b, msg);
    char* f[18] = {b};
    unsigned n = 1;
    for (char* p = b; *p; p++)
      if (*p == '|') {
        if (n == 18 || !p[1] || p[1] == '|') return false;
        *p = 0;
        f[n++] = p + 1;
      }
    uint32_t t, id;
    if (n < 4 || !number(f[2], t) || !number(f[3], id)) return false;
    if (leg) { receiveEgg(key,f,n,t,id,now,send); return true; }
    auto is = [&](const char* v) { return !strcmp(v, f[1]); };
    if (is("ACK") || is("ARRIVED") || is("RETURN") || is("BUSY")) {
      if (phase == Home || !dest.matches(key, t, id)) return true;
      if (is("ACK") && phase == Request) {
        if (int32_t(now - deadline) >= 0) return true;
        // Legacy RX requires exactly nine fields. S1 peers also accept panel and species.
        bool modern = n >= 5 && !strcmp(f[4], "S1");
        auto& g = s.traits;
        int used = snprintf(frame, sizeof frame, "LFG1|COMMIT|%u|%u|%c|%u|%u|%u|65535", t, id, mode,
                            s.colour, PetColour::fallback(g.scales), PetColour::fallback(g.eyes));
        if (modern) {
          if (body() > 6 || g.scales > 6 || g.eyes > 6)
            used += snprintf(frame + used, sizeof(frame) - used, "|H1|%u|%u|%u", body(), g.scales, g.eyes);
          unsigned idOnWire = species();
          if (idOnWire >= 256 && (n < 6 || strcmp(f[5], idOnWire >= 512 ? "L1" : "A1"))) idOnWire = 0;
          snprintf(frame + used, sizeof(frame) - used, "|P1|0|S1|%u", idOnWire);
        }
        beginPhase(Commit, now, "Sending");
      } else if (is("BUSY") && phase == Request) {
        phase = Home;
        result = "Host busy";
      } else if (is("ARRIVED") && (phase == Commit || phase == Uncertain)) {
        phase = Away;
        result = "Visiting";
      } else if (is("RETURN")) {
        bool community = phase != Request && n == 6 && !strcmp(f[4],"C") && !strcmp(f[5],"AQUARIUM1");
        if (community && s.age >= 5 && !s.rewardMs) {
          reward(5);
          s.rewardMs = 21600000;
        }
        phase = Home;
        result = community ? "Aquarium saved a copy" : "Returned";
        if (n == 6 && !strcmp(f[5], "CANCEL1")) result = "Visit cancelled";
      }
      return true;
    }
    bool same = visitor != Empty && host.matches(key, t, id);
    auto reply = [&](const char* verb) {
      if (lastReply && now - lastReply < 800 && !strcmp(verb, "BUSY")) return;
      lastReply = now;
      char out[80];
      const char* suffix = "";
      if (!strcmp(verb, "ACK")) suffix = species() >= 512 ? "|S1|L1" : species() >= 256 ? "|S1|A1" : "|S1";
      if (!strcmp(verb, "RETURN")) suffix = mode == 'C' ? "|C" : "|M";
      snprintf(out, sizeof out, "LFG1|%s|%u|%u%s%s", verb, t, id, suffix,
               cancelled && !strcmp(verb, "RETURN") ? "|CANCEL1" : "");
      send(key, out);
    };
    if (same && returning && (is("REQ") || is("COMMIT"))) return true;
    if (is("REQ")) {
      uint32_t st;
      if (n < 5 || !number(f[4], st) || st > 3) return false;
      if (same && visitor == Returned) {
        reply("RETURN");
        return true;
      }
      if (!same) {
        if (adoption != Idle || !s.hosting || sleeping || visitor == Reserved || visitor == Present) {
          reply("BUSY");
          return true;
        }
        host.set(key, t, id);
        cancelled = arrivedAck = false;
        arrivalAttempts = returnAttempts = ackCount = 0;
        guestStage = st;
        guestColour = 0;
        snprintf(guest, sizeof guest, "%.23s", n > 5 ? f[5] : "DX Fish");
        visitor = Reserved;
        expiry = now + 300000;
      }
      reply("ACK");
    } else if (is("COMMIT")) {
      if (!same) return true;
      if (visitor == Returned) {
        reply("RETURN");
        return true;
      }
      if (visitor == Reserved) {
        uint32_t c = 0;
        if (n != 4 && (n < 6 || (strcmp(f[4], "M") && strcmp(f[4], "C")) || !number(f[5], c) || c > 6))
          return false;
        // Modern DX supplies a legacy body colour before its optional H1/P1/S1 metadata.
        guestColour = (n >= 6 && !strcmp(f[4], "C") && c < 6) ? c : 4;
        guestTraits = Traits{};
        guestTraits.body = guestColour;
        uint32_t v;
        if (n >= 8 && number(f[6], v) && v <= 6) guestTraits.scales = v;
        if (n >= 8 && number(f[7], v) && v <= 6) guestTraits.eyes = v;
        if (n > 9 && !strcmp(f[9], "H1"))
          PetColour::extension(strstr(msg, "|H1|"), guestTraits.body, guestTraits.scales, guestTraits.eyes);
        guestSpecies = 0;
        bool hasSpecies = false;
        for (unsigned i = 9; i < n; ++i) {
          if (strcmp(f[i], "S1")) continue;
          if (hasSpecies || i+1 >= n || !number(f[i+1],guestSpecies) || guestSpecies > 65535) return false;
          hasSpecies = true;
        }
        visitor = Present;
        guestDue = now;
      }
      pollGuest(now, send);
    } else if (is("RECALL")) {
      if (!same) return true;
      if (visitor == Reserved) {
        cancelled = true;
        visitor = Returned;
      }
      if (visitor == Returned) reply("RETURN");
      else if (returnGuest(now)) pollGuest(now, send);
    } else
      return false;
    return true;
  }
};
extern SerenityPet pet;
