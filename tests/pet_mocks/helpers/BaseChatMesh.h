#pragma once
#include <stdint.h>
#include <string.h>

#define MAX_ANON_CONTACTS 8
struct ContactInfo {
  struct { uint8_t pub_key[32] = {1}; } id;
  const char* name = "Visitor";
  int type = ADV_TYPE_CHAT;
  bool isEmptySlot() const { return false; }
};
struct BaseChatMesh {
  ContactInfo peer;
  bool saved = true;
  int getNumContacts() { return saved ? 1 : 0; }
  bool getContactByIdx(int i, ContactInfo& c) {
    if (i != MAX_ANON_CONTACTS || !saved) return false;
    c = peer;
    return true;
  }
  ContactInfo* lookupContactByPubKey(const uint8_t* key, int len) {
    return saved && len == 32 && !memcmp(key, peer.id.pub_key, len) ? &peer : nullptr;
  }
};
