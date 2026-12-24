#include "SerenityPet.h"
#include <cassert>
#include <cstring>
#include <string>
#include <set>

int main() {
  using namespace animals;
  static_assert(sizeof(SerenityPet::SaveV2) == 36, "Preserve the original radio save layout");
  static_assert(sizeof(SerenityPet::Save) > sizeof(SerenityPet::SaveV2), "Distinct NVS format");
  SerenityPet p;
  p.s.id = 42;
  p.s.enabled = p.s.hosting = 1;
  p.s.age = 400;
  assert(p.s.valid());
  assert(p.species() == first);
  p.cycleDetail(true);
  p.cycleDetail(false);
  assert(p.s.traits.eyes == 0 && p.s.traits.scales == 0);
  p.randomColours(UINT32_MAX);
  assert(p.s.valid() && p.s.traits.eyes >= 8 && p.s.traits.scales >= 8 && p.body() >= 8);
  assert(p.s.colour == PetColour::fallback(p.body()));
  unsigned total[] = {76,15,18,43,1};
  std::set<std::string> tiles;
  std::set<unsigned> picks;
  for (unsigned i=0; i<76; ++i) picks.insert(choose(any,i));
  assert(picks.size()==76);
  for (auto id : picks) {
    assert(known(id));
    p.s.species = id;
    assert(p.s.valid());
    if (!available(id)) {
      assert(p.species() == first && p.s.species == id);
      assert(!p.selectAnimal(id,0));
      continue;
    }
    if (edition == 4) {
      assert(id == 0 && !p.selectAnimal(0,0));
      continue;
    }
    assert(p.selectAnimal(id,0));
    assert(p.species() == id && p.s.age == 400 && p.s.id == 42);
    auto animal = lookup(id);
    assert(animal.pixels && *animal.name);
    tiles.emplace(reinterpret_cast<const char*>(animal.pixels),64);
    Picker picker;
    picker.open(id);
    if (!edition) assert(picker.select(id) == -1);
    assert(!strcmp(picker.label(),animal.name));
    picker.move(-1);
    picker.move(1);
    assert(picker.select(id) == int(id) && !picker.active());
    uint8_t key[32] = {1};
    std::string msg;
    auto send = [&](const uint8_t*, const char* text) { msg = text; };
    SerenityPet host = p;
    host.s.id = 7;
    p.start(key,23,0);
    assert(!p.selectAnimal(first,1));
    p.poll(0,send);
    assert(host.receive(key,msg.c_str(),1,send));
    assert(msg.find(id>=512 ? "|S1|L1" : id>=256 ? "|S1|A1" : "|S1") != std::string::npos);
    assert(p.receive(key,msg.c_str(),2,send));
    p.poll(2,send);
    assert(host.receive(key,msg.c_str(),3,send));
    assert(host.guestSpecies == id && host.canBreed());
    assert(!host.selectAnimal(first,1));
    assert(host.breed(1));
    host.visitor=host.Empty;
    assert(!host.selectAnimal(first,1));
    assert(host.hatch(123,1) && host.species()==id);
    p.phase = p.Home;
    if (id>=256) {
      p.start(key,24,4);
      p.receive(key,"LFG1|ACK|24|42|S1",5,send);
      assert(strstr(p.frame,"|S1|0"));
      p.phase=p.Home;
    }
  }
  assert(tiles.size()==(edition==4 ? 0 : total[edition]));
  for (unsigned group=0; group<3; ++group) {
    for (unsigned i=0; i<count(group); ++i) {
      bool ok = p.selectAnimal(mystery+group,i);
      assert(ok == (!edition || edition == group+1));
      if (ok) assert(p.species()==group*256+i);
    }
  }
  assert(p.selectAnimal(any,75) == !edition);
  for (unsigned bad : {15u,255u,274u,511u,555u,772u,65536u,UINT32_MAX})
    assert(!p.selectAnimal(bad,1));
}
