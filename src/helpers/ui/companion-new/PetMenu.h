#pragma once
#include <helpers/AdvertDataHelpers.h>
#include <helpers/ui/PetScreen.h>
#include <helpers/ui/MomentaryButton.h>
#include <helpers/BaseChatMesh.h>

// Main-loop only. Keep a peer's key rather than trusting a contact index after a sync.
class PetMenu {
  enum Item { Back, Power, Feed, Clean, Colour, Hosting, Peer, Travel, Return, Breed, Hatch, Count };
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
    active = !active;
    item = pet.s.enabled ? Back : Power;
    notice = nullptr;
  }

  void input(int event, BaseChatMesh& mesh, const char* name) {
    notice = nullptr;
    if (event == BUTTON_EVENT_TRIPLE_CLICK) { active = false; return; }
    if (event != BUTTON_EVENT_LONG_PRESS) {
      armed = 0;
      int n = pet.s.enabled ? Count : Feed;
      item = (item + n + (event == BUTTON_EVENT_DOUBLE_CLICK ? -1 : 1)) % n;
      return;
    }
    if (item == Back) { active = false; return; }
    if (item == Power) {
      if (pet.phase != pet.Home || pet.visitor == pet.Present || pet.visitor == pet.Reserved) {
        notice = "Finish visit first";
        return;
      }
      pet.s.enabled = !pet.s.enabled;
      if (!pet.s.enabled) pet.s.hosting = 0;
      pet.dirty = true;
      return;
    }
    if (!pet.s.enabled) { item = Power; return; }
    switch (item) {
      case Feed:
        if (!pet.visible() || pet.sleeping) notice = "Away or asleep";
        else pet.feed();
        break;
      case Clean: pet.s.dirt = 0; pet.dirty = true; break;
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
    if (!pet.s.enabled && item > Power) item = Power;
    const char* actions[] = {"Exit Aquarium", pet.s.enabled ? "Disable pet" : "Enable pet",
      "Feed", "Clean", "Change colour", pet.s.hosting ? "Close hosting" : "Allow visitors",
      "Next destination", pet.phase == pet.Home ? "Visit" : "Recall", "Return guest", "Breed", "Retire and hatch"};
    const char* colours[] = {"Coral","Tangerine","Gold","Mint","Lagoon","Orchid"};
    int w = d.width(), h = d.height();
    bool tall = h >= 112;
    d.setColor(UIColor::primary_txt);
    d.setTextSize(1);
    char stats[40];
    snprintf(stats, sizeof(stats), "Food %u  Joy %u", pet.s.food, pet.s.happy);
    const char* detail = stats;
    if (item == Breed) detail = pet.s.pending ? "Egg ready" : pet.canBreed() ? "Ready" : "Two adults needed";
    if (item == Hatch) detail = pet.canHatch() ? "Replace parent" : "No egg or busy";
    if (item == Travel) detail = pet.result;
    if (item == Clean) detail = pet.s.dirt ? "Needs cleaning" : "Clean";
    if (item == Colour) detail = colours[pet.s.colour];
    if (item == Return) detail = pet.visitor == pet.Present ? (pet.returnPending(millis()) ? "Returning" : pet.guest) : "No guest";
    if (item == Peer) {
      auto c = peer < 0 ? nullptr : mesh.lookupContactByPubKey(key, 32);
      detail = c ? c->name : "None selected";
    }
    d.drawTextCentered(w / 2, 1, pet.s.enabled ? pet.life() : "Aquarium");
    d.drawTextEllipsized(2, h / 4, w - 4, notice ? notice : detail);
    d.drawTextCentered(w / 2, h / 2, actions[item]);
    d.drawTextCentered(w / 2, h - (tall ? 20 : 10), "Tap next / Hold OK");
    return d.isEink() ? 15000 : 1000;
  }
};
