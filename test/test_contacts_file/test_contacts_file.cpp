#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "../../examples/companion_radio/ContactsFile.h"

namespace {

constexpr size_t REC = 152;
using Rec = std::vector<uint8_t>;

// An in-memory file system, which counts what is written and can lose power part way through a write.
struct MemFS {
  std::map<std::string, std::vector<uint8_t>> files;
  size_t written = 0;
  long power = -1;    // bytes until the power goes (-1: never)

  struct File {
    MemFS* fs = nullptr;
    std::string name;
    size_t pos = 0;
    explicit operator bool() const { return fs != nullptr; }
    int read(uint8_t* buf, size_t len) {
      auto& d = fs->files[name];
      size_t n = std::min(len, d.size() - pos);
      memcpy(buf, d.data() + pos, n);
      pos += n;
      return (int) n;
    }
    size_t write(const uint8_t* buf, size_t len) {
      if (fs->power >= 0) {
        len = std::min(len, (size_t) fs->power);
        fs->power -= len;
      }
      auto& d = fs->files[name];
      d.insert(d.end(), buf, buf + len);
      fs->written += len;
      return len;
    }
    bool seek(uint32_t p) { pos = p; return p <= fs->files[name].size(); }
    size_t size() const { return fs->files[name].size(); }
    void close() {}
  };
  File openRead(const char* n) { return files.count(n) ? File{this, n} : File{}; }
  File openWrite(const char* n) { if (power == 0) return File{}; files[n].clear(); return File{this, n}; }
  File openAppend(const char* n) { return power == 0 ? File{} : File{this, n}; }
  bool failRemove = false;
  bool exists(const char* n) { return files.count(n); }
  bool remove(const char* n) {
    if (power != 0 && !failRemove) files.erase(n);
    return !exists(n);
  }
};

struct Node {
  ContactsFile<MemFS, REC> file{"/c", "/j"};
  std::vector<Rec> recs;
  size_t max = 1000;

  bool save(MemFS& fs) {
    return file.save(fs, [this](uint32_t& pos, uint8_t* rec) {
      if (pos >= recs.size()) return false;
      memcpy(rec, recs[pos++].data(), REC);
      return true;
    });
  }
  void load(MemFS& fs) {
    recs.clear();
    file.load(fs, [this](const uint8_t* rec) {
      if (recs.size() >= max) return false;
      recs.emplace_back(rec, rec + REC);
      return true;
    });
  }
};

Rec make(int seed) {
  std::mt19937 rng(seed);
  Rec r(REC);
  for (auto& b : r) b = rng();
  return r;
}

std::vector<Rec> loaded(MemFS& fs) {
  Node n;
  n.load(fs);
  return n.recs;
}

struct ContactsFileTest : ::testing::Test {
  MemFS fs;
  Node node;
  void fill(int n) {
    for (int i = 0; i < n; i++) node.recs.push_back(make(i));
    ASSERT_TRUE(node.save(fs));
  }
};

TEST_F(ContactsFileTest, FileIsThePlainRecordsOlderFirmwareReads) {
  fill(3);
  Rec all;
  for (auto& r : node.recs) all.insert(all.end(), r.begin(), r.end());
  EXPECT_EQ(all, fs.files["/c"]);
  EXPECT_EQ(0u, fs.files.count("/j"));
}

TEST_F(ContactsFileTest, OneChangeAppendsOneRecord) {
  fill(350);
  fs.written = 0;
  node.recs[7] = make(1000);
  ASSERT_TRUE(node.save(fs));
  EXPECT_LE(fs.written, REC + 14);
  EXPECT_EQ(node.recs, loaded(fs));
  fs.written = 0;
  ASSERT_TRUE(node.save(fs));   // nothing changed
  EXPECT_EQ(0u, fs.written);
}

TEST_F(ContactsFileTest, LastChangeWinsAndAddedRecordsLoad) {
  fill(5);
  node.recs[2] = make(50); ASSERT_TRUE(node.save(fs));
  node.recs[2] = make(51); node.recs.push_back(make(52)); ASSERT_TRUE(node.save(fs));
  node.recs[5] = make(53); ASSERT_TRUE(node.save(fs));
  EXPECT_EQ(5 * REC, fs.files["/c"].size());
  EXPECT_EQ(node.recs, loaded(fs));
}

TEST_F(ContactsFileTest, RemovalRewritesTheFile) {
  fill(10);
  node.recs[9] = make(60); ASSERT_TRUE(node.save(fs));
  node.recs.erase(node.recs.begin() + 3); ASSERT_TRUE(node.save(fs));
  EXPECT_EQ(9 * REC, fs.files["/c"].size());
  EXPECT_EQ(0u, fs.files.count("/j"));
  EXPECT_EQ(node.recs, loaded(fs));
  node.recs.clear(); ASSERT_TRUE(node.save(fs));
  EXPECT_TRUE(loaded(fs).empty());
}

TEST_F(ContactsFileTest, JournalStaysSmall) {
  fill(350);
  fs.written = 0;
  for (int i = 0; i < 1000; i++) {
    node.recs[i % 350] = make(2000 + i);
    ASSERT_TRUE(node.save(fs));
    ASSERT_LE(fs.files["/j"].size(), 8 + CONTACTS_JOURNAL_MAX * (REC + 6));
  }
  EXPECT_EQ(node.recs, loaded(fs));
  EXPECT_LT(fs.written, 1000u * 350 * REC / 50);   // against rewriting the file each time
}

TEST_F(ContactsFileTest, JournalOfAnotherFileIsIgnored) {
  fill(4);
  node.recs[0] = make(70); ASSERT_TRUE(node.save(fs));
  // older firmware loads the file alone and rewrites it
  auto& c = fs.files["/c"];
  c[REC + 1] ^= 1;
  auto expect = c;
  Node n;
  n.load(fs);
  ASSERT_EQ(4u, n.recs.size());
  EXPECT_EQ(Rec(expect.begin(), expect.begin() + REC), n.recs[0]);
  n.recs[1] = make(71); ASSERT_TRUE(n.save(fs));
  EXPECT_EQ(n.recs, loaded(fs));
}

TEST_F(ContactsFileTest, ErasedFilesAreWrittenAgain) {
  fill(4);
  node.recs[0] = make(80); ASSERT_TRUE(node.save(fs));
  fs.files.clear();
  ASSERT_TRUE(node.save(fs));
  EXPECT_EQ(node.recs, loaded(fs));
  node.recs[1] = make(81); ASSERT_TRUE(node.save(fs));
  fs.files.erase("/j");
  ASSERT_TRUE(node.save(fs));
  EXPECT_EQ(node.recs, loaded(fs));
}

TEST_F(ContactsFileTest, MoreRecordsThanRoomLoadsWhatFits) {
  fill(6);
  node.recs[1] = make(90); ASSERT_TRUE(node.save(fs));
  Node small;
  small.max = 4;
  small.load(fs);
  EXPECT_EQ(std::vector<Rec>(node.recs.begin(), node.recs.begin() + 4), small.recs);
  small.recs[3] = make(91); ASSERT_TRUE(small.save(fs));
  EXPECT_EQ(small.recs, loaded(fs));
}

TEST_F(ContactsFileTest, PowerLossWhileAppendingLosesOnlyThatChange) {
  fill(5);
  node.recs[4] = make(100); ASSERT_TRUE(node.save(fs));
  const auto before = node.recs;
  const auto files = fs.files;
  auto after = before;
  after[0] = make(101);
  after[2] = make(102);
  for (long cut = 0; cut <= 2 * (long) (REC + 6); cut++) {
    fs.files = files;
    fs.power = -1;
    Node n;
    n.load(fs);
    n.recs = after;
    fs.power = cut;
    n.save(fs);
    fs.power = -1;
    auto got = loaded(fs);
    ASSERT_EQ(5u, got.size()) << cut;
    for (int i = 0; i < 5; i++) ASSERT_TRUE(got[i] == before[i] || got[i] == after[i]) << cut;
    // and carries on from there
    Node next;
    next.load(fs);
    next.recs[3] = make(103);
    ASSERT_TRUE(next.save(fs));
    ASSERT_EQ(next.recs, loaded(fs)) << cut;
  }
}

static void* failAllocation(void*, size_t) { return nullptr; }

TEST_F(ContactsFileTest, AllocationFailureDoesNotTruncateContacts) {
  fill(100);
  node.recs[99] = make(500);
  ASSERT_TRUE(node.save(fs));
  ContactsFile<MemFS, REC, failAllocation> file("/c", "/j");
  std::vector<Rec> records;
  file.load(fs, [&](const uint8_t* r) {
    records.emplace_back(r, r + REC);
    return true;
  });
  ASSERT_EQ(node.recs, records);
  ASSERT_TRUE(file.save(fs, [&](uint32_t& i, uint8_t* r) {
    if (i >= records.size()) return false;
    memcpy(r, records[i++].data(), REC);
    return true;
  }));
  EXPECT_EQ(node.recs, loaded(fs));
}

TEST_F(ContactsFileTest, MigrationRetriesPartialBaseAndJournal) {
  fill(2);
  node.recs.push_back(make(300));
  ASSERT_TRUE(node.save(fs));
  for (long cut : {1L, 310L, 454L}) {
    MemFS src = fs, dst;
    dst.power = cut;
    ASSERT_FALSE(node.file.migrate(src, dst));
    ASSERT_EQ(fs.files, src.files);
    dst.power = -1;
    ASSERT_TRUE(node.file.migrate(src, dst));
    EXPECT_EQ(node.recs, loaded(dst));
    EXPECT_TRUE(src.files.empty());
  }
}

TEST_F(ContactsFileTest, DeletedJournalContactCannotReplayAfterSuccessfulSave) {
  fill(1);
  node.recs.push_back(make(99));
  ASSERT_TRUE(node.save(fs));
  node.recs.pop_back();
  fs.power = REC;  // cannot remove or invalidate the journal
  ASSERT_FALSE(node.save(fs));
  fs.power = -1;
  fs.failRemove = true;
  ASSERT_TRUE(node.save(fs));
  EXPECT_EQ(node.recs, loaded(fs));
}

TEST_F(ContactsFileTest, RandomChangesAndRestarts) {
  std::mt19937 rng(1);
  fill(20);
  for (int i = 0; i < 5000; i++) {
    switch (rng() % 10) {
      case 0: if (node.recs.size() < 60) node.recs.push_back(make(rng())); break;
      case 1: if (!node.recs.empty() && rng() % 4 == 0) node.recs.erase(node.recs.begin() + rng() % node.recs.size()); break;
      default: if (!node.recs.empty()) node.recs[rng() % node.recs.size()] = make(rng());
    }
    if (rng() % 3) {
      ASSERT_TRUE(node.save(fs));
      ASSERT_EQ(node.recs, loaded(fs)) << i;
      if (rng() % 5 == 0) node.load(fs);
    }
  }
}

}  // namespace

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
