#include <cassert>
#include <string>
#include <Arduino.h>
#define MAX_ADVERT_DATA_SIZE 32  // MeshCore.h, absent from the native Mesh stub
uint32_t esp_random() { return 1234567; }
#include <helpers/ui/companion-new/PetMenu.h>

SerenityPet pet;
ColorVal UIColor::primary_txt = 1, UIColor::window_bkg = 0;

struct Screen : DisplayDriver {
  bool paper;
  int pixels = 0;
  std::string text;
  Screen(int w, int h, bool eink) : DisplayDriver(w,h), paper(eink) {}
  bool isEink() override { return paper; }
  bool isOn() override { return true; }
  void turnOn() override {}
  void turnOff() override {}
  void clear() override { pixels = 0; text.clear(); }
  void startFrame(ColorVal) override { clear(); }
  void endFrame() override {}
  void setTextSize(int) override {}
  void setColor(ColorVal) override {}
  void setCursor(int x, int y) override {
    assert(x >= 0 && y >= 0 && x < width() && y < height());
  }
  void print(const char* value) override { text += value; }
  uint16_t getTextWidth(const char* value) override { return strlen(value)*6; }
  const uint8_t* mainSprite = nullptr;
  void drawXbm(int x, int y, const uint8_t* bits, int w, int h) override {
    assert(x >= 0 && y >= 0 && x+w <= width() && y+h <= height() && w % 8 == 0);
    if (w >= 32) mainSprite = bits;
    for (int i = 0; i < w*h/8; ++i) pixels += __builtin_popcount(bits[i]);
  }
  void drawRect(int x, int y, int w, int h) override {
    assert(x >= 0 && y >= 0 && x+w <= width() && y+h <= height());
    pixels += w*h;
  }
  void fillRect(int x, int y, int w, int h) override { drawRect(x,y,w,h); }
};

int main() {
  // ThinkNode M5 GxEPDDisplay uses a 128 by 128 logical area.
  Screen m5(128,128,true), oled(128,64,false), deck(320,240,false);
  PetMenu menu;
  BaseChatMesh mesh;
  menu.toggle();
  assert(menu.active && menu.render(m5, mesh) == 15000);
  assert(m5.text.find("Enable pet") != std::string::npos);
  auto press = [&](int event) { menu.input(event, mesh, "Local"); };
  press(BUTTON_EVENT_LONG_PRESS);
  assert(pet.s.enabled);
  pet.s.id = 7;
  pet.s.age = 360;
  press(BUTTON_EVENT_CLICK);
  press(BUTTON_EVENT_LONG_PRESS);
  assert(pet.s.food == 95);
  for (int i = 0; i < 4; ++i) press(BUTTON_EVENT_CLICK);
  press(BUTTON_EVENT_LONG_PRESS);  // choose destination
  press(BUTTON_EVENT_CLICK);
  mesh.saved = false;
  press(BUTTON_EVENT_LONG_PRESS);
  assert(pet.phase == pet.Home);
  mesh.saved = true;
  press(BUTTON_EVENT_LONG_PRESS);
  assert(pet.phase == pet.Request && pet.dest.key[0] == 1);
  press(BUTTON_EVENT_TRIPLE_CLICK);
  assert(!menu.active);
  pet.phase = pet.Home;
  auto checkStage = [&](unsigned age, const uint8_t* expected) {
    pet.s.age = age;
    m5.clear();
    m5.mainSprite = nullptr;
    drawPet(m5, "07:30", 3);
    assert(m5.mainSprite == expected && m5.pixels > 300);
  };
  checkStage(0, pet_art::egg0);
  checkStage(2, pet_art::egg1);
  checkStage(4, pet_art::egg2);
  checkStage(5, pet_art::fry);
  checkStage(60, pet_art::young);
  checkStage(360, pet_art::adult);
  pet.sleeping = true;
  checkStage(360, pet_art::asleep);
  pet.sleeping = false;
  pet.visitor = pet.Present;
  pet.guestStage = 2;
  pet.s.dirt = 5;
  pet.s.pending = 1;
  for (auto d : {&m5,&oled,&deck}) {
    for (unsigned i = 0; i < 600; ++i) {
      g_mock_millis = i*250;
      d->clear();
      drawPet(*d, "07:30", 3);
      assert(d->pixels > 50 && d->text.find("Adult") != std::string::npos);
    }
  }
  assert(m5.text.find("Food 95") != std::string::npos);
}
