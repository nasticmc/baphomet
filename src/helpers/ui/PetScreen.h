#pragma once
#include <Arduino.h>
#include "SerenityPet.h"
#include "DisplayDriver.h"

inline void drawPet(DisplayDriver& d, const char* clock, int unread) {
  int w = d.width(), h = d.height(), z = w >= 240 && h >= 120 ? 2 : 1;
  d.setTextSize(z);
  d.setColor(UIColor::primary_txt);
  d.drawTextLeftAlign(3, 2, clock);
  char count[24];
  snprintf(count, sizeof count, "%d new", unread);
  if (unread >= 0) d.drawTextRightAlign(w - 3, 2, count);
  // E-paper uses its configured clock cadence, with room for a persistent care summary.
  bool paper = d.isEink() && h >= 112;
  if (paper) {
    char stats[32];
    snprintf(stats, sizeof(stats), "Food %u  Joy %u", pet.s.food, pet.s.happy);
    d.drawTextCentered(w / 2, h - 34, stats);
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
      d.drawRect(w / 2 - 3 * z, h / 2 - 6 * z, 6 * z, 9 * z);
    else
      fish(paper ? (guest ? 30 : 48) : guest ? h / 3 : h / 2, pet.stage(), pet.body(), false);
  }
  if (guest) fish(paper ? 64 : 2 * h / 3, pet.guestStage, pet.guestTraits.body, true);
  d.setColor(UIColor::primary_txt);
  if (pet.s.pending) d.drawRect(w - 9 * z, h / 2, 5 * z, 7 * z);
  for (int i = 0; i < pet.s.dirt; i++) d.fillRect(4 + i * 5 * z, h - (paper ? 40 : 13 * z), 2 * z, 2 * z);
  d.drawTextCentered(w / 2, h - (paper ? 17 : 9 * z),
                     pet.sleeping                 ? "Sleeping"
                     : pet.phase == pet.Home      ? pet.life()
                     : pet.phase == pet.Uncertain ? "Retry recall"
                                                  : pet.result);
}
