#pragma once
#include <stdint.h>

// 0 combined, 1 water, 2 air, 3 land, 4 classic DX.
#ifndef BAPHOMET_PET_SET
#define BAPHOMET_PET_SET 0
#endif
static_assert(BAPHOMET_PET_SET >= 0 && BAPHOMET_PET_SET <= 4, "Invalid animal edition");
#include "AnimalTiles.h"

namespace animals {
constexpr unsigned edition = BAPHOMET_PET_SET;
constexpr unsigned first = edition == 2 ? 256 : edition == 3 ? 512 : 0;
inline unsigned count(unsigned set) { return set == 0 ? 15 : set == 1 ? 18 : set == 2 ? 43 : 0; }
inline bool known(unsigned id) { return (id & 255) < count(id >> 8); }
inline bool available(unsigned id) {
  return edition == 4 ? id == 0 : known(id) && (!edition || (id >> 8) + 1 == edition);
}
struct Animal { const char* name; const uint8_t* pixels; };
inline Animal lookup(unsigned id) {
  if (available(id)) {
    unsigned i = id & 255;
#if BAPHOMET_PET_SET == 0 || BAPHOMET_PET_SET == 1
    if (id < 256) return {names0[i], tiles0[i]};
#endif
#if BAPHOMET_PET_SET == 0 || BAPHOMET_PET_SET == 2
    if (id >> 8 == 1) return {names1[i], tiles1[i]};
#endif
#if BAPHOMET_PET_SET == 0 || BAPHOMET_PET_SET == 3
    if (id >> 8 == 2) return {names2[i], tiles2[i]};
#endif
  }
  return {"Tropical fish", nullptr};
}
inline unsigned pixel(const uint8_t* data, int x, int y) {
  return (data[4*y+x/4] >> (2*(x%4))) & 3;
}
// Values outside the protocol registry used only by the local selection UI.
constexpr unsigned mystery = 768, any = mystery + 3;
inline unsigned choose(unsigned choice, uint32_t sample) {
  if (choice < mystery || choice > any) return choice;
  if (choice != any) return (choice-mystery)*256 + sample%count(choice-mystery);
  sample %= 76;
  return sample < 15 ? sample : sample < 33 ? sample-15+256 : sample-33+512;
}

struct Picker {
  int group = -2, index = 0;
  bool active() const { return group != -2; }
  void close() { group = -2; }
  void open(unsigned species) {
    group = int(edition)-1;
    index = edition ? (species & 255)+1 : species >> 8;
  }
  int size() const { return group < 0 ? 5 : count(group)+2; }
  void move(int dir) { index = (index+size()+dir)%size(); }
  const char* label() const {
    if (index == size()-1) return "Back";
    if (group < 0) {
      const char* sets[] = {"Water","Air","Land","Mystery egg"};
      return sets[index];
    }
    return index ? lookup(group*256+index-1).name : "Mystery egg";
  }
  // Return a choice only when the user confirms an animal or mystery egg.
  int select(unsigned species) {
    if (index == size()-1) { close(); return -1; }
    if (group < 0 && index < 3) {
      group = index;
      index = (species>>8) == unsigned(group) ? (species & 255)+1 : 1;
      return -1;
    }
    int choice = group < 0 ? any : index ? group*256+index-1 : mystery+group;
    close();
    return choice;
  }
};
}
