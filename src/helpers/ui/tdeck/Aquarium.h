#pragma once
#include <initializer_list>
#include "../SerenityPet.h"

namespace deck_tank {
// The scene occupies rows 42..124 of the landscape display. Only the UI loop draws it.
template<class Canvas>
void scene(Canvas& g, const SerenityPet& fish, uint32_t frame, uint32_t sinceFeed) {
  unsigned habitat = fish.species() >> 8;
  if (habitat) {
    for (int i=0; i<10; ++i) g.fillRect(0,42+i*8,320,8,(habitat == 1 ? 0x3215 : 0x248d)+i*0x841);
    for (int i=0; i<3; ++i) {
      int x = 2 + (frame/3+i*100)%280;
      g.fillRect(x,55+i*7,35,4,0xbefb);
      g.fillRect(x+8,51+i*7,14,4,0xbefb);
    }
    g.fillRect(0,120,320,5,0x4549);
  } else {
    for (int i = 0; i < 10; ++i) g.fillRect(0, 42 + i*8, 320, 8, 0x040e - i*0x41);
    g.fillRect(0, 120, 320, 5, 0xb488);
    for (int i = 0; i < 32; ++i) g.fillRect((i*73)%317, 120 + i%4, 3, 1, 0xff36);
    for (int x : {8, 17, 27, 289, 302, 311}) {
      for (int j = 0; j < 4 + x%6; ++j) {
        int offset = ((j + frame/4 + x)%6);
        g.fillRect(x + (offset > 3 ? 6-offset : offset), 116-j*4, 4, 5, j%2 ? 0x36d2 : 0x2590);
      }
      g.drawCircle(x + 2, 115 - (frame*2 + x*5)%68, 2 + x%2, 0x9f7f);
    }
  }
  for (int i = 0; i < fish.s.dirt; ++i) g.fillCircle(60 + 15*i, 117, 2, 0xbc66);
  auto egg = [&](int x, int y, int r, unsigned age) {
    g.fillCircle(x, y, r, 0xffb8);
    g.fillCircle(x, y-r/2, r*3/4, 0xffb8);
    g.fillCircle(x-r/3, y+r/3, r/5, 0xe447);
    g.fillCircle(x+r/3, y-r/2, r/6, 0xe447);
    if (age >= 2) {
      g.drawLine(x-r, y, x-r/2, y-r/3, 0x1147);
      g.drawLine(x-r/2, y-r/3, x, y, 0x1147);
      if (age >= 4) g.drawLine(x, y, x+r-1, y-r/4, 0x1147);
    }
  };
  if (fish.s.pending) egg(268, 112, 7, 0);
  bool guest = fish.visitor == fish.Present;
  auto swim = [&](bool visiting) {
    const auto& traits = visiting ? fish.guestTraits : fish.s.traits;
    unsigned body = visiting ? traits.body : fish.body();
    bool asleep = !visiting && fish.sleeping;
    int z = 2 + ((visiting ? fish.guestStage : fish.stage()) >= 2);
    int t = (frame*3 + (visiting ? 190 : 0)) % 440;
    int dir = t < 220 ? 1 : -1;
    int x = asleep ? 150 : 50 + (dir == 1 ? t : 440-t);
    int y = guest ? (visiting ? 101 : 61) : 81;
    y += (frame/2)%6 < 3 ? 1 : -1;
    unsigned id = visiting ? fish.guestAnimal() : fish.species();
    if (id) {
      auto data = animals::lookup(id).pixels;
      if (guest) z = 2;
      else if (id>=512) y = 120-8*z-int(frame%2);
      for (int j=0; j<16; ++j) for (int i=0; i<16; ++i) {
        unsigned ink = animals::pixel(data,i,j);
        if (!ink) continue;
        unsigned gene = ink==1 ? body : ink==2 ? traits.scales : traits.eyes;
        unsigned colour = gene != 6 ? PetColour::rgb565(gene) : ink==3 ? 0x1083 : ink==2 ? 0xffba : 0xffff;
        g.fillRect(x+dir*(i-8)*z,y+(j-8)*z,z,z,colour);
      }
      return;
    }
    // Two fin positions, a dorsal crest, inherited stripes and a blinking eye.
    static const char* const rows[] = {
      "      fff      ", "     fffff     ", "f   oooooooo   ",
      "ff ooososoowoo ", "fffooososowewoo", "fffooososooowoo",
      "ff ooosfsooooo ", "f   oooffooo   ", "      fff      "};
    for (int j=0; j<9; ++j) for (int i=0; i<15; ++i) {
      char c = rows[j][i];
      if (c == ' ' || (i == 0 && (frame/2)%2)) continue;
      uint16_t ink = body == 6 ? 0xffff : PetColour::rgb565(body);
      if (c == 'f') ink = (ink >> 1 & 0x7bef) + 0x3186;
      if (c == 's') ink = traits.scales == 6 ? 0xffba : PetColour::rgb565(traits.scales);
      if (c == 'w') ink = 0xffff;
      if (c == 'e') ink = traits.eyes == 6 ? 0x1083 : PetColour::rgb565(traits.eyes);
      if ((asleep || frame%42 == 0) && (c == 'e' || c == 'w'))
        ink = j == 4 ? 0x1083 : body == 6 ? 0xffff : PetColour::rgb565(body);
      g.fillRect(x + dir*(i-7)*z, y + (j-4)*z, z, z, ink);
    }
  };
  if (fish.visible()) {
    if (fish.s.age < 5) egg(160 + (int)(frame/4%3)-1, guest ? 64 : 99, guest ? 12 : 19, fish.s.age);
    else swim(false);
  }
  if (guest) swim(true);
  if (sinceFeed < 1800)
    for (int i=0; i<5; ++i) g.fillCircle(126 + 17*i, 47 + sinceFeed/32 + i*3, 2, 0xff20);
}
}  // namespace deck_tank
