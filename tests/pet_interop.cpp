#include <cassert>
#include <string>
#include "SerenityPet.h"
#include "LoRagotchiRX.h"
#include "dx.h"
struct Backend : lrx::IO {
  std::string msg;
  bool save(const lrx::Journal& j) override { return lrx::valid(j); }
  bool send(const uint8_t*, const char* t, uint32_t&, uint32_t&) override {
    msg = t;
    return true;
  }
};
int main() {
  uint8_t key[32] = {1}, other[32] = {2}, owner[32] = {3};
  SerenityPet p;
  p.s.enabled = p.s.hosting = 1;
  p.s.id = 42;
  p.s.colour = 4;
  p.s.age = 360;
  auto dx = [](const uint8_t*, const char* text) { dxReceive(text); };
  p.start(key, 99, 1000);
  p.poll(1000, dx);
#ifdef MODERN_DX
  assert(response == "LFG1|ACK|99|42|S1");
#else
  assert(response == "LFG1|ACK|99|42");
#endif
  p.receive(other, response.c_str(), 1500, dx);
  assert(p.phase == p.Request);
  p.receive(key, response.c_str(), 2000, dx);
  p.poll(2001, dx);
  assert(loragotchiDXGuest.present && loragotchiDXGuest.stage == 2);
#ifdef MODERN_DX
  assert(loragotchiDXGuest.color == 4 && loragotchiDXGuest.colorCapable == (p.mode == 'C'));
#else
  assert(loragotchiDXGuest.color == (p.mode == 'C' ? 4 : 0));
#endif
  response.clear();
#ifdef MODERN_DX
  now = 25000;
#endif
  p.poll(15000, dx);
  assert(response == "LFG1|ARRIVED|99|42");
  p.receive(key, response.c_str(), 16000, dx);
  assert(p.phase == p.Away);
  p.recall(17000);
  p.poll(17000, dx);
  p.receive(key, response.c_str(), 18000, dx);
#ifdef MODERN_DX
  assert(peer.acknowledgeLoRaFishGuestReturn(peer.hash));
  loragotchiDXHome.destinationKnown = true;
  loragotchiDXLocalColorIndex = 3;
  loragotchiDXVisit.begin(LoRaFishVisit::Request, now);
#endif
  assert(p.phase == p.Home && !loragotchiDXGuest.present);
  auto& h = loragotchiDXHome;
  h.pending = true;
  h.txid = 88;
  h.fishid = 73;
  p.receive(key, "LFG1|REQ|88|73|1|Visitor", 20000, dx);
  std::string commit = response;
  assert(h.committing);
  p.receive(other, commit.c_str(), 21000, dx);
  assert(p.visitor == p.Reserved);
  p.receive(key, commit.c_str(), 22000, dx);
  assert(h.away && p.visitor == p.Present && p.guestColour == 3);
  auto tracked = [&](const uint8_t*, const char* text) {
    dxReceive(text);
    return SerenityPet::Delivery{true, 77, 1000};
  };
  assert(p.returnGuest(24000));
  p.poll(24000, tracked);
  assert(p.acknowledge(77));
  assert(h.returned && p.visitor == p.Returned);
  assert(!p.receive(key, "LFG1|REQ|4294967296|99|3", 25000, dx));
  assert(!p.receive(key, "hello", 25000, dx));
  Backend backend;
  lrx::Receiver rx(backend);
  assert(rx.begin(nullptr, 0));
  uint32_t now = 30000;
  auto send = [&](const uint8_t*, const char* msg) { assert(rx.receive(owner, msg, now)); };
  p.start(key, 111, now);
  p.poll(now, send);
  assert(backend.msg == "LFG1|ACK|111|42|S1");
  p.receive(key, backend.msg.c_str(), now, send);
  p.poll(now, send);
  assert(backend.msg == "LFG1|ARRIVED|111|42");
  p.receive(key, backend.msg.c_str(), now, send);
  assert(p.phase == p.Away);
  rx.tick(now + 4000);
  p.receive(key, backend.msg.c_str(), now + 5000, send);
  assert(p.phase == p.Home && !strcmp(p.result, "Aquarium saved a copy"));
  uint8_t out[90];
  auto n = rx.event(rx.nextEvent(), out);
  assert(n == 77);
  assert(rx.event(rx.nextEvent(), out, true) == 84 && out[77] == 5 && !out[78] && !out[79]);
  assert(rx.acknowledgeRadio(0));
  int len;
  while ((len = getchar()) != EOF) {
    uint8_t in[20];
    assert(len <= 20 && fread(in, 1, len, stdin) == size_t(len));
    size_t count = rx.command(in, len, out, 36000, key, 1);
    assert(count && count <= 20);
    putchar(count);
    fwrite(out, 1, count, stdout);
    fflush(stdout);
  }
}
