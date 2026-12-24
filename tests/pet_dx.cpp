#include "SerenityPet.h"
#include <cassert>
#include <string>

// A failed verification must not release the egg or overwrite the live fish.
struct Storage {
  SerenityPet::Save value;
  bool failWrite = true, failRead = false;
  size_t putBytes(const char*,const void* data,size_t size) {
    if (failWrite) return 0;
    memcpy(&value,data,size);
    return size;
  }
  size_t getBytes(const char*,void* data,size_t size) {
    if (failRead) return 0;
    memcpy(data,&value,size);
    return size;
  }
};

int main() {
  static_assert(sizeof(SerenityPet::SaveV3)==40,"0.13.0 save layout");
  SerenityPet quiet;
  quiet.s.enabled = 1;
  quiet.careClock = UINT32_MAX - 499;
  unsigned calls = 0;
  for (unsigned i=1; i<=60000; ++i) {
    uint32_t now = UINT32_MAX - 499 + i;
    if (quiet.serviceDue(now)) {
      quiet.tick(now,0,0);
      ++calls;
    }
  }
  assert(calls == 60);
  quiet.dirty = true;
  assert(quiet.serviceDue(quiet.careClock));
  quiet.dirty = false;
  quiet.visitor = quiet.Reserved;
  assert(quiet.serviceDue(quiet.careClock));
  quiet.visitor = quiet.Empty;
  quiet.adoption = quiet.Saving;
  assert(quiet.serviceDue(quiet.careClock));
  SerenityPet p;
  p.s.enabled=1;
  p.s.age=400;
  p.s.id=7;
  uint8_t a[32]={1}, b[32]={1};
  b[31]=2;
  std::string out;
  unsigned sends=0;
  auto send=[&](const uint8_t* key,const char* msg) {
    assert(!memcmp(key,a,32));
    out=msg;
    ++sends;
    return SerenityPet::Delivery(true,1,500);
  };
  // Timing across millis rollover, bounded retries and expiry.
  uint32_t t=UINT32_MAX-50;
  assert(p.beginAdoption(a,t,1,2));
  p.poll(t,send);
  assert(out=="LEG1|HELLO|1|2|H1");
  for (unsigned i=1;i<=25;i++) p.poll(t+i*4999,send);
  assert(sends==4 && p.adoption==p.Idle);
  assert(p.beginAdoption(a,1,1,2));
  assert(p.cancelAdoption());
  p.receive(a,"LEG1|READY|1|2|H1",2,send);
  assert(p.adoption==p.Idle);
  assert(p.beginAdoption(a,2,0,4294967295u));
  p.poll(2,send);
  const char* ready="LEG1|READY|0|4294967295|H1";
  const char* offer="LEG1|EGG|0|4294967295|19|65535|H1|12|6|247";
  p.receive(b,ready,3,send);
  p.receive(a,offer,4,send);
  assert(p.adoption==p.Probing);
  p.receive(a,ready,5,send);
  p.receive(b,offer,6,send);
  for (auto bad : {"LEG1|EGG|0|4294967295|19|0|H1|12|6|247",
                   "LEG1|EGG|0|4294967295|19|1|H1|12|7|247",
                   "LEG1|EGG|0|4294967295|19|1|H1|12|6|248",
                   "LEG1|EGG|0|4294967295|19|1|H1|12|6|247|1",
                   "LEG1|EGG|0|4294967294|19|1|H1|12|6|247"}) p.receive(a,bad,7,send);
  assert(p.adoption==p.Choosing && !p.canChange());
  p.receive(a,offer,8,send);
  assert(p.adoption==p.Saving && !p.cancelAdoption());
  Storage store;
  out.clear();
  assert(!p.finishAdoption(store,8,send));
  store.failWrite=false;
  store.failRead=true;
  assert(!p.finishAdoption(store,5008,send));
  store.failRead=false;
  assert(!p.finishAdoption(store,10007,send));
  assert(out.empty() && p.s.id==7);
  assert(p.finishAdoption(store,10008,send));
  assert(out=="LEG1|SAVED|0|4294967295|19");
  SerenityPet reboot;
  reboot.s=store.value;
  assert(reboot.s.valid() && reboot.s.age==0 && reboot.s.generation==65535);
  assert(reboot.body()==12 && reboot.s.traits.eyes==247);
  reboot.s.age=56;
  out.clear();
  reboot.receive(b,offer,1,send);
  reboot.receive(a,"LEG1|EGG|0|4294967295|19|65535|H1|13|6|247",2,send);
  assert(out.empty());
  reboot.receive(a,offer,3,send);
  assert(out=="LEG1|SAVED|0|4294967295|19" && reboot.s.age==56);

  SerenityPet care;
  care.s.enabled=1;
  care.s.id=7;
  care.s.age=10;
  for(int i=0;i<20;++i) care.activity();
  assert(care.s.happy==83 && care.s.mealMs==3600000 && care.s.events==20);
  care.tick(90000,0,0);
  assert(care.s.dirt==1 && !care.s.wasteMs);
  care.tick(1800000,0,0);
  assert(care.s.happy==81);
  care.clean();
  care.clean();
  assert(care.s.happy==84);
  care.tick(3600000,1735689600+23*3600,0);
  assert(!care.s.mealMs && care.s.happy==84 && care.sleeping);
  care.sleeping=false;
  assert(care.play(0,0));
  for(int i=0;i<5;++i) assert(care.play(i%2?-1:1,i%2?0:7));
  assert(care.wins==5 && care.s.happy==89 && !care.play(1,3));
  auto visit=[&](bool commit){
    care.start(a,31,10);
    if(commit) care.receive(a,"LFG1|ACK|31|7|S1",10,send);
    care.receive(a,"LFG1|RETURN|31|7|C|AQUARIUM1",11,send);
  };
  visit(false);
  assert(care.s.happy==89);
  visit(true);
  visit(true);
  assert(care.s.happy==94 && care.s.rewardMs==21600000);
  care.s.pending=1;
  assert(care.hatch(44,40) && care.s.rewardMs==21600000 && care.s.happy==80);
}
