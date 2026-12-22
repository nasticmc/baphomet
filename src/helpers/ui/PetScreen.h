#pragma once
#include <Arduino.h>
#include <stdlib.h>
#include "SerenityPet.h"
#include "DisplayDriver.h"
#include "PetArt.h"

// Keep the paper scene stable between clock refreshes. All sprite widths are byte aligned.
inline void drawPaperTank(DisplayDriver& d) {
  using namespace pet_art;
  const int w = d.width(), h = d.height();
  const int floor = h - 43;
  const int cx = w / 2, cy = (16 + floor) / 2;
  const bool guest = pet.visitor == pet.Present;
  const bool pair = pet.visible() && guest;
  d.fillRect(3, floor, w - 6, 2);
  d.drawXbm(3, floor - 21, weed, 24, 21);
  d.drawXbm(w - 27, floor - 21, weed, 24, 21);
  d.drawXbm(12, 22, bubble, 8, 7);
  d.drawXbm(w - 25, 31, bubble, 8, 7);
  d.drawXbm(w - 17, 18, bubble, 8, 7);
  if (pet.visible()) {
    const int x = pair ? cx - 24 : cx;
    if (pet.s.age < 5) {
      const auto* shell = pet.s.age >= 4 ? egg2 : pet.s.age >= 2 ? egg1 : egg0;
      if (pair || floor < 72) d.drawXbm(x - 16, cy - 14, eggSmall, 32, 28);
      else d.drawXbm(cx - 32, floor - 56, shell, 64, 56);
    } else if (!pair && pet.stage() >= 2 && floor >= 72) {
      d.drawXbm(cx - 32, cy - 28, pet.sleeping ? asleep : adult, 64, 56);
    } else if (pet.stage() == 0) {
      d.drawXbm(x - 16, cy - 14, fry, 32, 28);
    } else {
      d.drawXbm(x - 20, cy - 18, young, 40, 35);
    }
  }
  if (guest) d.drawXbm(cx + (pair ? 24 : 0) - 20, cy - 18, visitor, 40, 35);
  if (pet.s.pending) d.drawXbm(w - 43, floor - 14, eggTiny, 16, 14);
  for (int i = 0; i < pet.s.dirt; ++i) d.fillRect(27 + i * 4, floor - 4, 2, 2);
  char stats[32];
  snprintf(stats, sizeof(stats), "Food %u  Joy %u", pet.s.food, pet.s.happy);
  d.drawTextCentered(cx, h - 35, stats);
  const char* status = !pet.visible() ? (pet.phase == pet.Uncertain ? "Retry recall" : pet.result)
                       : pet.sleeping ? "Sleeping" : pet.life();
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

inline void drawPet(DisplayDriver& d, const char* clock, int unread) {
  int w = d.width(), h = d.height(), z = w >= 240 && h >= 120 ? 2 : 1;
  d.setTextSize(z);
  d.setColor(UIColor::primary_txt);
  d.drawTextLeftAlign(3, 2, clock);
  char count[24];
  snprintf(count, sizeof count, "%d new", unread);
  if (unread >= 0) d.drawTextRightAlign(w - 3, 2, count);
  if (d.isEink() && w >= 112 && h >= 112) {
    drawPaperTank(d);
    return;
  }
  unsigned frame = millis() / 250;
  auto fish = [&](int y, unsigned stage, unsigned colour, bool visitor) {
    int scale = z * (stage >= 2 ? 2 : 1);
    int range = w - 16 * scale;
    if (range <= 0) return;
    int t = ((visitor ? frame + 31 : frame) * 2 * z) % (range * 2);
    bool left = t > range;
    int x = (left ? range * 2 - t : t) + scale;
    if (!visitor && pet.sleeping) {
      x = w / 2 - 6 * scale;
      left = false;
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
  bool guest = pet.visitor == pet.Present;
  if (pet.visible()) {
    if (pet.s.age < 5)
      drawShell(d, w / 2, guest ? h / 3 : h / 2, z, pet.s.age);
    else
      fish(guest ? h / 3 : h / 2, pet.stage(), pet.body(), false);
  }
  if (guest) fish(2 * h / 3, pet.guestStage, pet.guestTraits.body, true);
  d.setColor(UIColor::primary_txt);
  if (pet.s.pending) drawShell(d, w - 11 * z, h / 2, z, 0);
  for (int i = 0; i < pet.s.dirt; i++) d.fillRect(4 + i * 5 * z, h - 13 * z, 2 * z, 2 * z);
  d.drawTextCentered(w / 2, h - 9 * z,
                     pet.sleeping                 ? "Sleeping"
                     : pet.phase == pet.Home      ? pet.life()
                     : pet.phase == pet.Uncertain ? "Retry recall"
                                                  : pet.result);
}
