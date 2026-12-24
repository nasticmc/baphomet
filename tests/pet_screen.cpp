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
  uint32_t signature = 0;
  std::string text, lastLine;
  int lastY = 0;
  Screen(int w, int h, bool eink) : DisplayDriver(w,h), paper(eink) {}
  bool isEink() override { return paper; }
  bool isOn() override { return true; }
  void turnOn() override {}
  void turnOff() override {}
  void clear() override { pixels = 0; signature = 0; text.clear(); }
  void startFrame(ColorVal) override { clear(); }
  void endFrame() override {}
  void setTextSize(int) override {}
  void setColor(ColorVal) override {}
  void setCursor(int x, int y) override {
    lastY = y;
    assert(x >= 0 && y >= 0 && x < width() && y < height());
  }
  void print(const char* value) override { text += value; lastLine = value; }
  uint16_t getTextWidth(const char* value) override { return strlen(value)*6; }
  const uint8_t* mainSprite = nullptr;
  void drawXbm(int x, int y, const uint8_t* bits, int w, int h) override {
    assert(x >= 0 && y >= 0 && x+w <= width() && y+h <= height() && w % 8 == 0);
    signature = signature*31 + x + y*width();
    if (w >= 32) mainSprite = bits;
    for (int i = 0; i < w*h/8; ++i) pixels += __builtin_popcount(bits[i]);
  }
  void drawRect(int x, int y, int w, int h) override {
    assert(x >= 0 && y >= 0 && x+w <= width() && y+h <= height());
    signature = signature*31 + x + y*width() + w*h;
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
  assert(menu.active && menu.render(m5, mesh) == 2000);
  assert(m5.text.find("Enable pet") != std::string::npos);
  auto press = [&](int event) { menu.input(event, mesh, "Local"); };
  press(BUTTON_EVENT_LONG_PRESS);
  assert(pet.s.enabled);
  pet.s.id = 7;
  pet.s.age = 360;
  const char* options[] = {"Feed","Clean","Change colour","Allow visitors","Next destination",
                           "Visit","Return guest","Breed","Retire and hatch","Markings","Eyes",
                           "Surprise colours","Guess game","Adopt egg","Choose animal","Back to tank"};
  for (auto action : options) {
    for (auto screen : {&m5, &oled}) {
      screen->clear();
      assert(menu.render(*screen,mesh) == (screen->paper ? 4000 : 250));
      assert(screen->pixels > 50 && screen->lastLine == action);
      assert(screen->lastY > screen->height()*3/4);
      assert(screen->text.find("Disable") == std::string::npos);
    }
    press(BUTTON_EVENT_CLICK);
  }
  press(BUTTON_EVENT_DOUBLE_CLICK);
  press(BUTTON_EVENT_LONG_PRESS);
  assert(!menu.active && pet.s.enabled);
  menu.toggle();
  // From Feed go backwards past Back to the habitat selector.
  press(BUTTON_EVENT_DOUBLE_CLICK);
  press(BUTTON_EVENT_DOUBLE_CLICK);
  press(BUTTON_EVENT_LONG_PRESS);
  press(BUTTON_EVENT_CLICK);       // Air
  press(BUTTON_EVENT_LONG_PRESS);  // Eagle
  press(BUTTON_EVENT_CLICK);       // Bird
  press(BUTTON_EVENT_CLICK);       // Owl
  menu.render(m5,mesh);
  assert(m5.lastLine == "Owl" && pet.species() == 0);
  press(BUTTON_EVENT_LONG_PRESS);
  assert(pet.species() == 258);
  press(BUTTON_EVENT_LONG_PRESS);
  press(BUTTON_EVENT_DOUBLE_CLICK);
  press(BUTTON_EVENT_DOUBLE_CLICK);
  // Back from Air
  press(BUTTON_EVENT_LONG_PRESS);
  assert(pet.species() == 258);
  press(BUTTON_EVENT_TRIPLE_CLICK);
  assert(pet.selectAnimal(0,0));
  menu.toggle();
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
  pet.s.enabled = false;
  menu.toggle();
  pet.s.enabled = true;  // enabled remotely while the enable prompt was visible
  press(BUTTON_EVENT_LONG_PRESS);
  assert(pet.s.enabled);
  menu.toggle();
  auto checkStage = [&](unsigned age, const uint8_t* expected) {
    pet.s.age = age;
    m5.clear();
    m5.mainSprite = nullptr;
    drawPet(m5, "07:30", 3);
    assert(m5.mainSprite == expected && m5.pixels > 300);
  };
  g_mock_millis = 0;
  checkStage(0, pet_art::egg0);
  checkStage(2, pet_art::egg1);
  checkStage(4, pet_art::egg2);
  checkStage(5, pet_art::fry);
  checkStage(60, pet_art::young);
  checkStage(360, pet_art::adult);
  pet.sleeping = true;
  checkStage(360, pet_art::asleep);
  pet.sleeping = false;
  assert(tankInterval(true, false) == 4000 && tankInterval(false, true) == 60000);
  assert(tankInterval(true, true) == 60000 && tankInterval(true, true, 5) == 300000);
  Screen e213(125,61,true), e290(148,64,true);
  for (auto d : {&m5, &e213, &e290, &oled, &deck}) {
    auto signature = [&](unsigned ms, bool idle) {
      g_mock_millis = ms;
      d->clear();
      drawPet(*d, "07:30", 3, idle);
      return d->signature;
    };
    for (bool idle : {false,true}) {
      const auto interval = tankInterval(d->paper, idle);
      for (unsigned age : {0, 2, 4, 5, 60, 360, 4320}) {
        pet.s.age = age;
        auto first = signature(0, idle);
        assert(signature(interval-1, idle) == first);
        assert(signature(interval, idle) != first);
        for (unsigned i=2; i<32; ++i) signature(i*interval, idle);
      }
    }
  }
  for (unsigned id=1; id<=554; ++id) {
    if (!animals::known(id)) continue;
    pet.s.species = pet.guestSpecies = id;
    for (auto d : {&m5, &oled, &deck, &e213, &e290}) {
      for (auto visitor : {pet.Empty,pet.Present}) {
        pet.visitor = visitor;
        d->clear();
        drawPet(*d,"07:30",3);
        assert(d->pixels > 20 && d->text.find(animals::lookup(id).name)!=std::string::npos);
      }
    }
  }
  pet.s.species = pet.guestSpecies = 0;
  pet.visitor = pet.Empty;
  g_mock_millis = 4000;
  checkStage(360, pet_art::adultStroke);
  g_mock_millis = 8000;
  checkStage(360, pet_art::adultLeft);
  g_mock_millis = 16000;
  checkStage(360, pet_art::blinkLeft);
  pet.visitor = pet.Present;
  pet.guestStage = 2;
  pet.s.dirt = 5;
  pet.s.pending = 1;
  for (auto d : {&m5,&oled,&deck,&e213,&e290}) {
    for (unsigned i = 0; i < 600; ++i) {
      g_mock_millis = i*250;
      d->clear();
      drawPet(*d, "07:30", 3);
      assert(d->pixels > 50 && d->text.find("Adult") != std::string::npos);
    }
  }
  assert(m5.text.find("Food 95") != std::string::npos);
}
