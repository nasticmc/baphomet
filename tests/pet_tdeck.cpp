#include "tdeck/Aquarium.h"
#include <cassert>

struct TankCanvas {
  unsigned hash = 0;
  void fillRect(int x, int y, int w, int h, unsigned colour) {
    assert(x >= 0 && y >= 42 && x+w <= 320 && y+h <= 125);
    hash = hash*31 + x + y*320 + colour;
  }
  void drawLine(int x, int y, int a, int b, unsigned c) {
    fillRect(x,y,1,1,c);
    fillRect(a,b,1,1,c);
  }
  void fillCircle(int x, int y, int r, unsigned c) { fillRect(x-r,y-r,2*r+1,2*r+1,c); }
  void drawCircle(int x, int y, int r, unsigned c) { fillCircle(x,y,r,c); }
};

int main() {
  SerenityPet p;
  p.s.enabled = 1;
  p.s.dirt = 5;
  p.s.pending = 1;
  auto render = [&](unsigned frame, unsigned fed = UINT32_MAX) {
    TankCanvas canvas;
    deck_tank::scene(canvas,p,frame,fed);
    return canvas.hash;
  };
  for (unsigned age : {0,2,4,5,60,360,4320}) {
    p.s.age = age;
    for (unsigned i=0; i<440; ++i) {
      p.guestStage = i%4;
      p.sleeping = i%2;
      p.visitor = p.Present;
      render(i,i*4);
      p.visitor = p.Empty;
      render(i);
    }
  }
  for (unsigned id=1; id<=554; ++id) {
    if (!animals::known(id)) continue;
    p.s.species = p.guestSpecies = id;
    for (auto visitor : {p.Empty,p.Present}) {
      p.visitor = visitor;
      for (int i=0;i<100;i++) render(i);
    }
  }
  p.s.species = p.guestSpecies = 0;
  p.visitor = p.Empty;
  p.sleeping = false;
  assert(render(0) != render(1));
  assert(render(1) != render(1,500));
  p.changeColour();
  unsigned colour = render(1);
  p.changeColour();
  assert(colour != render(1));
  colour = render(1);
  p.visitor = p.Present;
  assert(render(1) != colour);
}
