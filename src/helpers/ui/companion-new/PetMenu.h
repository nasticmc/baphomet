#pragma once
#include <helpers/AdvertDataHelpers.h>
#include <helpers/ui/PetScreen.h>
#include <helpers/ui/MomentaryButton.h>
#include <helpers/BaseChatMesh.h>

// Main-loop only. Keep a peer's key rather than trusting a contact index after a sync.
class PetMenu {
  enum Item { Feed, Clean, Colour, Hosting, Peer, Travel, Return, Breed, Hatch, Markings, Eyes, Surprise, Higher, Lower, Adopt, Animal, Back, Enable };
  animals::Picker picker;
  uint32_t armed = 0;
  int item = Back, peer = -1;
  uint8_t key[32] = {};
  const char* notice = nullptr;

  void nextPeer(BaseChatMesh& mesh) {
    const int count = mesh.getNumContacts();
    ContactInfo c;
    for (int i = 0; i < count; ++i) {
      peer = (peer + 1) % count;
      if (mesh.getContactByIdx(MAX_ANON_CONTACTS + peer, c) && !c.isEmptySlot() && c.type == ADV_TYPE_CHAT) {
        memcpy(key, c.id.pub_key, sizeof(key));
        return;
      }
    }
    peer = -1;
    notice = "No chat contacts";
  }

 public:
  bool active = false;

  void toggle() {
    armed = 0;
    picker.close();
    active = !active;
    item = pet.s.enabled ? Feed : Enable;
    notice = nullptr;
  }

  void input(int event, BaseChatMesh& mesh, const char* name) {
    notice = nullptr;
    if (event == BUTTON_EVENT_TRIPLE_CLICK) { active = false; return; }
    if (!pet.s.enabled) picker.close();
    if (picker.active()) {
      if (event == BUTTON_EVENT_LONG_PRESS) {
        int choice = picker.select(pet.species());
        if (choice >= 0 && !pet.selectAnimal(choice,esp_random())) notice = "Visit or egg active";
      } else picker.move(event == BUTTON_EVENT_DOUBLE_CLICK ? -1 : 1);
      return;
    }
    if (event != BUTTON_EVENT_LONG_PRESS) {
      armed = 0;
      if (!pet.s.enabled) item = item == Back ? Enable : Back;
      else {
        const int count = Back + 1;
        int dir = event == BUTTON_EVENT_DOUBLE_CLICK ? -1 : 1;
        do { item = (item + count + dir) % count; } while ((item == Animal && animals::edition == 4) || (item == Lower && !pet.playing()));
      }
      return;
    }
    if (item == Back) { active = false; return; }
    if (item == Enable) {
      if (pet.s.enabled) { item = Feed; return; }
      if (pet.phase != pet.Home || pet.visitor == pet.Present || pet.visitor == pet.Reserved) {
        notice = "Finish visit first";
        return;
      }
      pet.s.enabled = true;
      item = Feed;
      pet.dirty = true;
      return;
    }
    if (!pet.s.enabled) { item = Enable; return; }
    if (pet.adoption != pet.Idle) {
      if (item == Adopt) pet.cancelAdoption();
      else notice = pet.result;
      return;
    }
    switch (item) {
      case Higher:
      case Lower:
        if (!pet.play(pet.playing() ? (item == Higher ? 1 : -1) : 0,esp_random())) notice = "Wait for wake";
        break;
      case Adopt: {
        auto c = peer < 0 ? nullptr : mesh.lookupContactByPubKey(key,32);
        if (!c || c->type != ADV_TYPE_CHAT || !strstr(c->name,"🥚")) notice = "Pick egg contact";
        else if (armed && millis()-armed<8000) {
          armed = 0;
          if (!pet.beginAdoption(key,millis(),esp_random(),esp_random())) notice = "Visit or egg active";
        } else { armed=millis(); notice="Replace? Hold again"; }
        break;
      }
      case Markings:
      case Eyes:
      case Surprise:
        if (pet.phase != pet.Home) notice = "Recall first";
        else if (item == Surprise) pet.randomColours(esp_random());
        else pet.cycleDetail(item == Eyes);
        break;
      case Animal:
        if (pet.canChange()) picker.open(pet.species());
        else notice = "Visit or egg active";
        break;
      case Feed:
        if (!pet.visible() || pet.sleeping) notice = "Away or asleep";
        else pet.feed();
        break;
      case Clean: pet.clean(); break;
      case Colour:
        if (pet.phase != pet.Home) { notice = "Recall first"; break; }
        pet.changeColour();
        break;
      case Hosting: pet.s.hosting = !pet.s.hosting; pet.dirty = true; break;
      case Peer: nextPeer(mesh); break;
      case Travel:
        if (pet.phase == pet.Recall) break;
        if (pet.phase != pet.Home) pet.recall(millis());
        else if (pet.sleeping || pet.s.age < 5) notice = "Asleep or egg";
        else if (peer < 0 || !mesh.lookupContactByPubKey(key, 32)) notice = "Pick destination";
        else {
          pet.setName(name);
          pet.start(key, esp_random() | 1, millis());
        }
        break;
      case Breed:
        notice = pet.breed(esp_random()) ? "Egg ready" : "Cannot breed";
        break;
      case Hatch:
        if (!pet.canHatch()) { notice = "No egg or busy"; break; }
        if (armed && millis() - armed < 8000) {
          pet.hatch(esp_random() | 1, millis());
          armed = 0;
          notice = "New generation";
        } else {
          armed = millis();
          notice = "Hold to confirm";
        }
        break;
      case Return:
        if (!pet.returnGuest(millis())) notice = "No guest or busy";
        break;
    }
  }

  int render(DisplayDriver& d, BaseChatMesh& mesh) {
    if (!pet.s.enabled) { picker.close(); if (item != Back) item = Enable; }
    if (pet.s.enabled && item == Enable) item = Feed;
    const char* actions[] = {"Feed", "Clean", "Change colour",
      pet.s.hosting ? "Close hosting" : "Allow visitors", "Next destination",
      pet.phase == pet.Home ? "Visit" : "Recall", "Return guest", "Breed",
      "Retire and hatch", "Markings", "Eyes", "Surprise colours",
      pet.playing() ? "Higher" : "Guess game", pet.playing() ? "Lower" : "Guess game",
      pet.adoption == pet.Idle ? "Adopt egg" : "Cancel adoption", "Choose animal", "Back to tank", "Enable pet"};
    if (!pet.s.enabled) {
      d.setColor(UIColor::primary_txt);
      d.setTextSize(1);
      d.drawTextCentered(d.width()/2, d.height()/2 - 16, notice ? notice : "Aquarium");
      d.drawTextCentered(d.width()/2, d.height()/2 + 2, item == Back ? "Back" : actions[item]);
      return 2000;
    }
    char stats[40];
    snprintf(stats, sizeof(stats), "Food %u  Joy %u", pet.s.food, pet.s.happy);
    const char* detail = stats;
    if (item == Animal) detail = !picker.active() ? animals::lookup(pet.species()).name :
        picker.group < 0 ? "Choose habitat" : "Choose animal";
    if (item == Higher || item == Lower) detail = pet.score();
    if (item == Adopt) detail = pet.adoption == pet.Idle ? "Use destination" : pet.result;
    if (item == Breed) detail = pet.s.pending ? "Egg ready" : pet.canBreed() ? "Ready" : "Two adults needed";
    if (item == Hatch) detail = pet.canHatch() ? "Replace parent" : "No egg or busy";
    if (item == Travel) detail = pet.result;
    if (item == Clean) detail = pet.s.dirt ? "Needs cleaning" : "Clean";
    if (item == Colour) detail = pet.pigmentName(pet.body());
    if (item == Eyes) detail = pet.pigmentName(pet.s.traits.eyes);
    if (item == Markings) detail = pet.pigmentName(pet.s.traits.scales);
    if (item == Surprise) detail = "Randomise all";
    if (item == Return) detail = pet.visitor == pet.Present ? (pet.returnPending(millis()) ? "Returning" : pet.guest) : "No guest";
    if (item == Peer || (item == Travel && pet.phase == pet.Home)) {
      auto c = peer < 0 ? nullptr : mesh.lookupContactByPubKey(key, 32);
      detail = c ? c->name : "None selected";
    }
    if ((item == Hatch || item == Adopt) && armed && millis() - armed >= 8000) {
      armed = 0;
      notice = nullptr;
    }
    drawPet(d, pet.life(), -1, false, 1, picker.active() ? picker.label() : actions[item], notice ? notice : detail);
    return tankInterval(d.isEink(), false);
  }
};
