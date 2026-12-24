#pragma once
#include <Arduino.h>
#include <stdlib.h>
#include "SerenityPet.h"
#include "DisplayDriver.h"
#include "PetArt.h"

// E-paper moves in discrete steps. Preserve longer user-selected idle clock intervals.
inline uint32_t tankInterval(bool paper, bool idle, unsigned clockStep = 1) {
  if (!paper) return 250;
  if (idle && clockStep > 1) return clockStep * 60000UL;
  return idle || pet.sleeping ? 30000 : 4000;
}

inline void drawAnimal(DisplayDriver& d, bool guest, int cx, int cy, int scale, bool left) {
  auto tile = animals::lookup(guest ? pet.guestAnimal() : pet.species()).pixels;
  if (!tile) return;
#ifdef PET_COLOR
  auto& traits = guest ? pet.guestTraits : pet.s.traits;
  unsigned body = guest ? traits.body : pet.body();
#endif
  for (int y=0; y<16; ++y) for (int x=0; x<16; ++x) {
    auto ink = animals::pixel(tile,x,y);
    if (!ink) continue;
    int px = cx+((left ? 15-x : x)-8)*scale, py = cy+(y-8)*scale;
#ifdef PET_COLOR
    if (!d.isEink()) {
      unsigned gene = ink == 1 ? body : ink == 2 ? traits.scales : traits.eyes;
      d.setColor(gene != 6 ? PetColour::rgb565(gene) : ink == 3 ? 0x1083 : ink == 2 ? 0xffba : 0xffff);
    } else
#endif
    {
      // Keep thin wings and tentacles connected even at one pixel per cell.
      if (ink == 3 && animals::pixel(tile,x>0 ? x-1 : x,y) == 1) continue;
      if (ink == 2 && scale > 1) {
        for (int row=0; row<scale; row+=2) d.fillRect(px,py+row,scale,1);
        continue;
      }
    }
    d.fillRect(px,py,scale,scale);
  }
  d.setColor(UIColor::primary_txt);
}

inline void drawPaperTank(DisplayDriver& d, unsigned frame, const char* action, const char* detail) {
  using namespace pet_art;
  const int w = d.width(), h = d.height();
  const int floor = h - 43;
  const int cx = w / 2, cy = (16 + floor) / 2;
  const bool guest = pet.visitor == pet.Present;
  const bool pair = pet.visible() && guest;
  const int wave[] = {0, 1, 2, 1, 0, -1, -2, -1};
  const int phase = frame % 8, bob = wave[phase];
  const bool left = phase >= 2 && phase < 6;
  const bool stroke = phase & 1;
  d.fillRect(3, floor, w - 6, 2);
  if (pet.species() >= 256) {
    for (int x : {6, w-26}) {
      d.fillRect(x+bob,24,19,2);
      d.fillRect(x+5+bob,21,9,3);
      if (pet.species() >= 512)
        for (int i=0; i<6; ++i) d.fillRect(x+i*3,floor-3-i%3,1,3+i%3);
    }
  } else {
    d.drawXbm(3, floor - 21, weed, 24, 21);
    d.drawXbm(w - 27, floor - 21, weed, 24, 21);
    d.drawXbm(10 + bob, 41 - 3 * phase, bubble, 8, 7);
    d.drawXbm(w - 18 - bob, 40 - 3 * ((phase+3)%8), bubble, 8, 7);
  }
  if (pet.visible()) {
    // Leave a separate lane on the right for a visitor, and clear the nest below.
    const int x = pair ? cx - 23 + bob : cx + (pet.sleeping ? 0 : bob * 4);
    const int y = cy + (stroke ? -1 : 1) - (pet.s.pending ? 3 : 0);
    if (pet.s.age < 5) {
      const auto* shell = pet.s.age >= 4 ? egg2 : pet.s.age >= 2 ? egg1 : egg0;
      if (pair || floor < 72) d.drawXbm(x - 16, y - 14, eggSmall, 32, 28);
      else d.drawXbm(cx - 32 + bob, floor - 56, shell, 64, 56);
    } else if (pet.species()) {
      int scale = pair || floor < 72 ? 2 : pet.stage() >= 2 ? 4 : 3;
      int centre = pet.species() >= 512 ? floor-8*scale-(stroke?1:0) : y;
      drawAnimal(d,false,x,centre,scale,left && !pair);
    } else if (!pair && pet.stage() >= 2 && floor >= 72) {
      const auto* pose = pet.sleeping ? asleep : frame % 16 == 4 ? blinkLeft
                         : left ? (stroke ? adultLeftStroke : adultLeft)
                                : (stroke ? adultStroke : adult);
      d.drawXbm(x - 32, y - 28, pose, 64, 56);
    } else if (pet.stage() == 0) {
      const auto* pose = left && !pair ? (stroke ? fryLeftStroke : fryLeft) : (stroke ? fryStroke : fry);
      d.drawXbm(x - 16, y - 14, pose, 32, 28);
    } else {
      const auto* pose = left && !pair ? (stroke ? youngLeftStroke : youngLeft) : (stroke ? youngStroke : young);
      d.drawXbm(x - 20, y - 18, pose, 40, 35);
    }
  }
  if (guest) {
    const int x = pair ? cx + 23 - bob : cx - bob*5;
    const auto* pose = pair || !left ? (stroke ? youngLeft : youngLeftStroke) : (stroke ? young : youngStroke);
    if (pet.guestAnimal()) drawAnimal(d,true,x,cy+bob,2,pair || !left);
    else d.drawXbm(x - 20, cy - 20 + bob, pose, 40, 35);
  }
  if (pet.s.pending) d.drawXbm(w - 43, floor - 14, eggTiny, 16, 14);
  for (int i = 0; i < pet.s.dirt; ++i) d.fillRect(27 + i * 4, floor - 4, 2, 2);
  char stats[32];
  snprintf(stats, sizeof(stats), "Food %u  Joy %u", pet.s.food, pet.s.happy);
  const char* info = detail ? detail : stats;
  if (d.getTextWidth(info) <= w - 6) d.drawTextCentered(cx, h - 35, info);
  else d.drawTextEllipsized(3, h - 35, w - 6, info);
  const char* status = !pet.visible() ? (pet.phase == pet.Uncertain ? "Retry recall" : pet.result)
                       : pet.sleeping ? "Sleeping" : pet.life();
  if (pet.species() && pet.phase == pet.Home && !pet.sleeping && pet.s.age >= 5) status = animals::lookup(pet.species()).name;
  if (action) status = action;
  if (d.getTextWidth(status) <= w - 6) d.drawTextCentered(cx, h - 18, status);
  else d.drawTextEllipsized(3, h - 18, w - 6, status);
}

// Rounded, speckled shell for small OLED and colour screens.
inline void drawShell(DisplayDriver& d, int x, int y, int z, unsigned age) {
  static const uint8_t widths[] = {2,4,5,6,6,7,7,8,8,8,8,8,7,7,6,5,3};
  for (int row = 0; row < 17; ++row) {
    int radius = widths[row];
    for (int i = -radius; i <= radius; ++i) {
      bool edge = !row || row == 16 || i == -radius || i == radius ||
                  (row && (i < -widths[row-1] || i > widths[row-1]));
      bool spots = (row == 4 && i == 2) || (row == 12 && i >= -4 && i <= -2) ||
                   (row == 11 && i == 3);
      bool crack = age >= 2 && (age >= 4 || i <= 0) && row == 7 + abs(i % 4 - (i < 0 ? -2 : 2));
      if (edge || spots || crack) d.fillRect(x + i*z, y + (row-8)*z, z, z);
    }
  }
}

inline void drawPet(DisplayDriver& d, const char* clock, int unread, bool idle = false, unsigned step = 1,
                    const char* action = nullptr, const char* detail = nullptr) {
  int w = d.width(), h = d.height(), z = w >= 240 && h >= 120 ? 2 : 1;
  d.setTextSize(z);
  d.setColor(UIColor::primary_txt);
  const bool largePaper = d.isEink() && w >= 112 && h >= 112;
  if (detail && !largePaper) d.drawTextEllipsized(3, 1, w - 6, detail);
  else d.drawTextLeftAlign(3, 2, clock);
  char count[24];
  snprintf(count, sizeof count, "%d new", unread);
  if (unread >= 0) d.drawTextRightAlign(w - 3, 2, count);
  unsigned frame = millis() / tankInterval(d.isEink(), idle, step);
  if (largePaper) {
    drawPaperTank(d, frame, action, detail);
    return;
  }
  const bool paper = d.isEink();
  const bool guest = pet.visitor == pet.Present;
  const bool pair = guest && pet.visible();
  const int sway = (int)(frame % 4) - 2;
  // Small displays keep the centre clear for fish and show two live care meters.
  if (!detail && w >= 112 && h >= 58) {
    const int meter = 12*z;
    for (int i=0; i<2; ++i) {
      int x = w/2 + (i ? 2*z : -meter-2*z);
      int level = i ? pet.s.happy : pet.s.food;
#ifdef PET_COLOR
      d.setColor(i ? 0x5fda : 0xfd46);
#endif
      d.drawRect(x, 4*z, meter, 5*z);
      int filled = (meter-2)*level/100;
      if (filled) d.fillRect(x+1, 4*z+1, filled, 5*z-2);
    }
#ifdef PET_COLOR
    d.setColor(0x76df);
#endif
    for (int i=0; i<3 && pet.species()<256; ++i) {
      int y = h - 18*z - (frame*(paper ? 5 : 2) + 9*i) % (h-31*z);
      d.drawRect((i ? w-(5+i*4)*z : 5*z) + sway, y, 3*z, 3*z);
    }
    d.setColor(UIColor::primary_txt);
  }
  auto fish = [&](int y, unsigned stage, unsigned colour, bool visitor) {
    int scale = z * (stage >= 2 ? 2 : 1);
    int range = w - 16 * scale - (pet.s.pending ? 21*z : 0);
    if (range <= 0) return;
    int t = ((visitor ? frame + 31 : frame) * (paper ? 9 : 2) * z) % (range * 2);
    bool left = t > range;
    int x = (left ? range * 2 - t : t) + scale;
    if (!visitor && pet.sleeping) {
      x = w / 2 - 6 * scale;
      left = false;
    }
    unsigned id = visitor ? pet.guestAnimal() : pet.species();
    if (id) {
      int size = pair || h < 58*z ? 1 : scale;
      int centre = !pair && id >= 512 ? h-12*z-size*8 : y;
      drawAnimal(d,visitor,x+7*scale,centre,size,left);
      return;
    }
    static const char* rows[] = {"      ###    ", " #  #######  ", " ## ######## ", " ########### ",
                                 " ## ######## ", " #  #######  ", "      ###    "};
#ifdef PET_COLOR
    auto& genes = visitor ? pet.guestTraits : pet.s.traits;
    uint16_t base = colour == 6 ? 0xffff : PetColour::rgb565(colour);
#else
    d.setColor(UIColor::primary_txt);
#endif
    for (int j = 0; j < 7; j++)
      for (int i = 0; i < 13; i++) {
        if (rows[j][i] != '#' || (i == 1 && frame % 2 && (j == 1 || j == 5))) continue;
        bool eye = i == 9 && j == 2;
#ifdef PET_COLOR
        if (eye && genes.eyes == 6) continue;
        bool stripe = (i == 5 || i == 7) && j >= 2 && j <= 4 && genes.scales != 6;
        d.setColor(eye ? PetColour::rgb565(genes.eyes) : stripe ? PetColour::rgb565(genes.scales) : base);
#else
        if (eye) continue;
#endif
        d.fillRect(x + (left ? 12 - i : i) * scale, y + (j - 3) * scale, scale, scale);
      }
  };
  if (pet.visible()) {
    if (pet.s.age < 5)
      drawShell(d, w / 2 + sway, pair ? h / 3 : h / 2, z, pet.s.age);
    else
      fish(pair ? h / 3 : h / 2, pet.stage(), pet.body(), false);
  }
  if (guest) fish(pair ? 2 * h / 3 : h / 2, pet.guestStage, pet.guestTraits.body, true);
  d.setColor(UIColor::primary_txt);
  if (pet.s.pending) drawShell(d, w - 11 * z, h / 2, z, 0);
  for (int i = 0; i < pet.s.dirt; i++) d.fillRect(4 + i * 5 * z, h - 13 * z, 2 * z, 2 * z);
  const char* label = pet.phase == pet.Uncertain ? "Retry recall" : pet.phase != pet.Home ? pet.result
                      : pet.sleeping ? "Sleeping" : pet.life();
  if (pet.species() && pet.phase == pet.Home && !pet.sleeping && pet.s.age >= 5) label = animals::lookup(pet.species()).name;
  if (action) label = action;
  if (d.getTextWidth(label) > w - 6) d.drawTextEllipsized(3, h - 10*z, w - 6, label);
  else d.drawTextCentered(w/2, h - 10*z, label);
}
