#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef CONTACTS_JOURNAL_MAX
  #define CONTACTS_JOURNAL_MAX   64    // changed contacts kept in the journal before the contacts file is rewritten
#endif

/**
 * Keeps an array of fixed size records in a file, without rewriting the whole file each time one of them changes.
 *
 * The file itself is just the records, one after another (the same format as always). Changed and added records are
 * appended to a small journal instead, and applied over the file when loading. Only appends are needed, which are
 * cheap on SPIFFS and on LittleFS alike (LittleFS would copy all that follows a record changed in place).
 * The file is rewritten, and the journal removed, when the journal is full or records were removed.
 *
 *   journal:  magic (4), CRC of the file it belongs to (4), then entries
 *   entry:    record index (2), record, CRC of both (4)
 *
 * A journal which doesn't belong to the file (eg. an older firmware rewrote it) is ignored, as is an entry cut short
 * by a loss of power. What changed is found by comparing a checksum of each record with the one last saved, so
 * callers don't need to keep track.
 *
 * FS needs openRead(name), openWrite(name) (truncates), openAppend(name) and remove(name).
 */
template <class FS, size_t REC_SIZE, void* (*resizeBuffer)(void*, size_t) = realloc>
class ContactsFile {
  static const uint32_t MAGIC = 0x314A4E43;   // "CNJ1"
  static const size_t HEADER_SIZE = 8;
  static const size_t ENTRY_SIZE = 2 + REC_SIZE + 4;

  const char* _name;
  const char* _journal_name;
  uint32_t* _saved = NULL;    // checksum of each record, as last saved
  uint32_t _count = 0, _capacity = 0;
  uint32_t _base_count = 0;   // records in the file (the rest are in the journal)
  uint32_t _base_crc = 0;
  int _entries = 0;           // in the journal
  bool _in_sync = false;      // false: next save has to rewrite the file

public:
  ContactsFile(const char* name, const char* journal_name) : _name(name), _journal_name(journal_name) { }
  ~ContactsFile() { free(_saved); }

  static uint32_t crc32(uint32_t crc, const uint8_t* data, size_t len) {
    static const uint32_t table[16] = {
      0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
      0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C
    };
    crc = ~crc;
    while (len--) {
      crc ^= *data++;
      crc = (crc >> 4) ^ table[crc & 15];
      crc = (crc >> 4) ^ table[crc & 15];
    }
    return ~crc;
  }

  /** \param  loaded  bool loaded(const uint8_t* rec), returns false when there is no room for more */
  template <class Loaded>
  void load(FS& fs, Loaded loaded) {
    uint8_t rec[ENTRY_SIZE];
    uint16_t index[CONTACTS_JOURNAL_MAX];   // which record each journal entry is for
    int entries = 0;

    _count = _base_count = _base_crc = 0;
    _entries = 0;
    _in_sync = true;

    auto journal = fs.openRead(_journal_name);
    if (journal) {
      uint32_t head[2];
      bool ours = journal.read((uint8_t *) head, HEADER_SIZE) == (int) HEADER_SIZE && head[0] == MAGIC && head[1] == fileCrc(fs);
      while (ours && entries < CONTACTS_JOURNAL_MAX && journal.read(rec, ENTRY_SIZE) == (int) ENTRY_SIZE && entryValid(rec)) {
        memcpy(&index[entries++], rec, 2);
      }
      // left over from another file, or its end is damaged: don't append to it
      if (journal.size() != HEADER_SIZE + entries * ENTRY_SIZE || entries == 0) _in_sync = false;
      _entries = entries;
    }

    auto file = fs.openRead(_name);
    bool more = file ? true : false;
    if (more && file.size() % REC_SIZE != 0) _in_sync = false;   // cut short
    for (uint32_t i = 0; ; i++) {
      if (more) {
        more = file.read(rec, REC_SIZE) == (int) REC_SIZE;
        if (more) {
          _base_crc = crc32(_base_crc, rec, REC_SIZE);
          _base_count++;
        }
      }
      int e = entries - 1;
      while (e >= 0 && index[e] != i) e--;   // the last one counts
      if (e >= 0) {
        if (!journal.seek(HEADER_SIZE + e * ENTRY_SIZE + 2) || journal.read(rec, REC_SIZE) != (int) REC_SIZE) {
          _in_sync = false;
          if (!more) break;
          continue;
        }
      } else if (!more) {
        break;  // EOF
      }
      if (!loaded((const uint8_t *) rec)) {
        _in_sync = false;
        break;
      }
      // Tracking is optional. Keep loading even if the checksum allocation failed.
      if (_in_sync && !setSaved(i, crc32(0, rec, REC_SIZE))) _in_sync = false;
      _count = i + 1;
    }
    if (file) file.close();
    if (journal) journal.close();
  }

  /** \param  next  bool next(uint32_t& pos, uint8_t* rec), gets the record at/after pos and moves pos past it. */
  template <class Next>
  bool save(FS& fs, Next next) {
    if (_in_sync) {
      uint8_t rec[REC_SIZE];
      uint32_t pos = 0, total = 0;
      int changed = 0;
      while (next(pos, rec)) {
        if (total >= _count || crc32(0, rec, REC_SIZE) != _saved[total]) changed++;
        total++;
      }
      if (total >= _count && total <= 0xFFFF && _entries + changed <= CONTACTS_JOURNAL_MAX && filesPresent(fs)) {
        if (changed == 0 || append(fs, next)) return true;
      }
    }
    return rewrite(fs, next);
  }

  // The marker keeps a partial copy from becoming authoritative after a restart.
  // Return false to continue using the primary store until migration succeeds.
  bool migrate(FS& src, FS& dst) {
    const char* pending = "/contacts.tmp";
    if (!src.exists(_name)) return true;
    if (dst.exists(_name) && !dst.exists(pending)) return true;
    auto marker = dst.openWrite(pending);
    if (!marker) return false;
    marker.close();
    if (!dst.exists(pending) || !copyVerified(src, dst, _name)) return false;
    if (src.exists(_journal_name)) {
      if (!copyVerified(src, dst, _journal_name)) return false;
    } else if (!dst.remove(_journal_name)) {
      return false;
    }
    if (!dst.remove(pending)) return false;
    if (src.remove(_name)) src.remove(_journal_name);
    return true;
  }

private:
  static bool copyVerified(FS& src, FS& dst, const char* name) {
    auto in = src.openRead(name);
    if (!in) return false;
    auto out = dst.openWrite(name);
    if (!out) { in.close(); return false; }
    uint8_t buf[64];
    size_t size = in.size(), left = size;
    uint32_t expected = 0;
    while (left) {
      size_t n = left < sizeof(buf) ? left : sizeof(buf);
      if (in.read(buf, n) != (int)n || out.write(buf, n) != n) break;
      expected = crc32(expected, buf, n);
      left -= n;
    }
    in.close();
    out.close();
    if (left) return false;
    auto check = dst.openRead(name);
    if (!check) return false;
    uint32_t actual = 0;
    left = size;
    while (left) {
      size_t n = left < sizeof(buf) ? left : sizeof(buf);
      if (check.read(buf, n) != (int)n) break;
      actual = crc32(actual, buf, n);
      left -= n;
    }
    bool ok = !left && check.size() == size && actual == expected;
    check.close();
    return ok;
  }

  static bool entryValid(const uint8_t* entry) {
    uint32_t crc;
    memcpy(&crc, &entry[2 + REC_SIZE], 4);
    return crc == crc32(0, entry, 2 + REC_SIZE);
  }

  uint32_t fileCrc(FS& fs) {
    uint8_t rec[REC_SIZE];
    uint32_t crc = 0;
    auto file = fs.openRead(_name);
    if (file) {
      while (file.read(rec, REC_SIZE) == (int) REC_SIZE) crc = crc32(crc, rec, REC_SIZE);
      file.close();
    }
    return crc;
  }

  // the file system may have been erased, or a file removed, since the last save
  bool filesPresent(FS& fs) {
    auto file = fs.openRead(_name);
    if (!file) return false;
    bool ok = file.size() == _base_count * REC_SIZE;
    file.close();
    if (ok && _entries > 0) {
      auto journal = fs.openRead(_journal_name);
      if (!journal) return false;
      ok = journal.size() == HEADER_SIZE + _entries * ENTRY_SIZE;
      journal.close();
    }
    return ok;
  }

  bool setSaved(uint32_t idx, uint32_t crc) {
    if (idx >= _capacity) {
      uint32_t* bigger = (uint32_t *) resizeBuffer(_saved, (idx + 32) * sizeof(uint32_t));
      if (bigger == NULL) return false;
      _saved = bigger;
      _capacity = idx + 32;
    }
    _saved[idx] = crc;
    return true;
  }

  template <class Next>
  bool append(FS& fs, Next next) {
    _in_sync = false;   // until all is written
    auto journal = _entries > 0 ? fs.openAppend(_journal_name) : fs.openWrite(_journal_name);
    if (!journal) return false;

    bool ok = true;
    if (_entries == 0) {
      uint32_t head[2] = { MAGIC, _base_crc };
      ok = journal.write((const uint8_t *) head, HEADER_SIZE) == HEADER_SIZE;
    }
    uint8_t entry[ENTRY_SIZE];
    uint32_t pos = 0;
    for (uint32_t i = 0; ok && next(pos, &entry[2]); i++) {
      uint32_t crc = crc32(0, &entry[2], REC_SIZE);
      if (i < _count && crc == _saved[i]) continue;

      uint16_t idx = i;
      memcpy(entry, &idx, 2);
      uint32_t entry_crc = crc32(0, entry, 2 + REC_SIZE);
      memcpy(&entry[2 + REC_SIZE], &entry_crc, 4);
      ok = journal.write(entry, ENTRY_SIZE) == ENTRY_SIZE && setSaved(i, crc);
      if (ok) {
        _entries++;
        if (i >= _count) _count = i + 1;
      }
    }
    journal.close();
    _in_sync = ok;
    return ok;
  }

  template <class Next>
  bool rewrite(FS& fs, Next next) {
    _in_sync = false;
    auto file = fs.openWrite(_name);
    if (!file) return false;

    uint8_t rec[REC_SIZE];
    uint32_t pos = 0, n = 0, crc = 0;
    bool ok = true, tracked = true;
    while (ok && next(pos, rec)) {
      ok = file.write(rec, REC_SIZE) == REC_SIZE;
      crc = crc32(crc, rec, REC_SIZE);
      tracked = tracked && setSaved(n, crc32(0, rec, REC_SIZE));
      n++;
    }
    file.close();
    if (!ok) return false;

    // A deletion can restore the original base CRC. Never acknowledge it
    // while an older journal can still replay against that base.
    if (!fs.remove(_journal_name)) {
      auto stale = fs.openWrite(_journal_name);
      if (!stale) return false;
      stale.close();
      auto check = fs.openRead(_journal_name);
      if (!check) return false;
      bool empty = check.size() == 0;
      check.close();
      if (!empty) return false;
    }
    _count = _base_count = n;
    _base_crc = crc;
    _entries = 0;
    _in_sync = tracked;   // no memory for the checksums: rewrite every time
    return true;
  }
};
