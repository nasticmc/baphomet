#pragma once
#include <initializer_list>
#include <math.h>
#include "../SerenityPet.h"

namespace deck_tank {
// Light a curved surface in RGB565 with a cool highlight above the midline.
inline unsigned shade(unsigned colour, int value) {
  int r = ((colour>>11)*value)>>7, g = (((colour>>5)&63)*value)>>7, b = ((colour&31)*value)>>7;
  if (value>134) { g+=(value-134)/3; b+=(value-134)/4; }
  return ((r>31?31:r)<<11) | ((g>63?63:g)<<5) | (b>31?31:b);
}

// Orthographic projection of a lit ellipsoid. Morphology and stripe placement
// follow the markings allele. The tail pivots separately from the body.
template<class Canvas>
void waterPet(Canvas& g, int cx, int cy, int dir, int r, uint32_t frame,
              unsigned body, const SerenityPet::Traits& genes, bool puffer, bool asleep) {
  int style = puffer ? 3 : genes.scales % 3;
  int rx = r*(style == 3 ? 11 : style==2 ? 12 : 17)/10;
  int ry = style == 1 ? r*4/5 : r;
  unsigned base = body == 6 ? 0xffff : PetColour::rgb565(body);
  unsigned marks = genes.scales == 6 ? 0xffdd : PetColour::rgb565(genes.scales);
  int swing = asleep ? 0 : int(sinf(frame*.48f)*r*.35f);
  for (int i=0;i<=r;++i) {
    int h = 1+i*2/3;
    g.fillRect(cx-dir*(rx-2+i),cy-h+swing*i/r,1,2*h,shade(base,80+i*50/r));
    if (style==2 || style==0) {
      int fin = i*(style==2?4:2)/10;
      g.fillRect(cx-dir*i,cy-ry-fin,1,fin+ry/2+1,shade(base,95+i));
    }
  }
  for (int j=-ry; j<=ry; ++j) {
    float ny = float(j)/ry;
    float across = 1-ny*ny;
    int span = int(rx*sqrtf(across));
    for (int i=-span;i<=span;++i) {
      float nx = float(i)/rx;
      float nz = sqrtf(fmaxf(0,across-nx*nx));
      int brightness = 72+int(66*nz-45*ny+14*nx);
      if (ny<-.35f && ny>-.58f && nz>.79f) brightness+=24;
      bool stripe = style==0 ? (abs(i+rx/2)<r/5 || abs(i-r/4)<r/6) :
                    style==2 ? abs(i+j/3)<r/5 : style==3 ? ((i+rx)%5==0 && (j+ry)%4==0) : ny>.52f;
      g.fillRect(cx+dir*i,cy+j,1,1,shade(stripe?marks:base,brightness));
    }
  }
  int x = cx+dir*rx*3/5, y = cy-ry/5;
  if (asleep || frame%96<2) g.fillRect(x-2,y,5,1,0x1083);
  else {
    g.fillCircle(x,y,r/5+1,0xffff);
    g.fillCircle(x,y,r/5,genes.eyes==6 ? 0x1083 : PetColour::rgb565(genes.eyes));
    g.fillRect(x,y-1,1,1,0xffff);
  }
}

// The scene occupies rows 42..124 of the landscape display. Only the UI loop draws it.
template<class Canvas>
void scene(Canvas& g, const SerenityPet& fish, uint32_t frame, uint32_t sinceFeed) {
  uint32_t motion = frame;
  if (fish.s.depth) frame = frame*4/15;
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
    if (fish.s.depth) for (int k=0;k<7;++k) {
      int x = 3+(motion/3+k*47)%304;
      int y = 53+(k*11)%43;
      g.fillRect(x,y,7,2,0x24f1);
      g.fillRect(x-2,y-1,2,4,0x24f1);
    }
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
    int lift = 0;
    if (fish.s.depth && id<15) {
      float angle = (motion%560)*.011219974f+(visiting ? 3.14159f : 0);
      x = asleep ? 156 : 160-int(101*cosf(angle));
      dir = sinf(angle)<0 ? -1 : 1;
      y = (guest ? (visiting?101:62) : 82)+int(sinf(3*angle)* (guest?2:7));
      lift = int(2*sinf(angle));
      if (id<=1) {
        unsigned stage = visiting ? fish.guestStage : fish.stage();
        int radius = (guest ? 9 : 11) + int(stage)*2 + lift;
        if (guest && radius>12) radius=12;
        waterPet(g,x,y,dir,radius,motion,body,traits,id==1,asleep);
        return;
      }
      z = guest ? 2 : z+(lift>0 ? 1 : 0);
    }
    if (id) {
      auto data = animals::lookup(id).pixels;
      const PetColour::Palette palette(body,traits.scales,traits.eyes);
      const float tail = fish.s.depth && id<15 && !asleep ? sinf(motion*.4f)*.4f : 0;
      if (guest) z = 2;
      else if (id>=512) y = 120-8*z-int(frame%2);
      for (int j=0; j<16; ++j) for (int i=0; i<16; ++i) {
        unsigned ink = animals::pixel(data,i,j);
        if (!ink) continue;
        unsigned colour = palette.inks[ink];
        if (ink != 3) colour = shade(colour,fish.s.depth && id<15 ?
            156-j*5-abs(i-8)*3 : j==15 || !animals::pixel(data,i,j+1) ? 94 : 136-j*2);
        const int py = y+(j-8)*z+(i<5 ? int(tail*(5-i)) : 0);
        const int px = x+dir*(i-8)*z;
        g.fillRect(px,py,z,z,colour);
        if (ink==3 && z>=3 && j && animals::pixel(data,i,j-1)!=3)
          g.fillRect(px,py,1,1,0xffff);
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
  if (guest) swim(true);
  if (fish.visible()) {
    if (fish.s.age < 5) egg(160 + (int)(frame/4%3)-1, guest ? 64 : 99, guest ? 12 : 19, fish.s.age);
    else swim(false);
  }
  if (fish.s.depth && !habitat) for (int x : {5,24,286,309})
    for (int i=0;i<6;++i) g.fillRect(x+int(sinf(motion*.08f+i*.4f)*i),116-4*i,4,4,0x4730);
  if (sinceFeed < 1800)
    for (int i=0; i<5; ++i) g.fillCircle(126 + 17*i, 47 + sinceFeed/32 + i*3, 2, 0xff20);
}
}  // namespace deck_tank
