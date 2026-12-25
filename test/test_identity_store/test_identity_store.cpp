#include <gtest/gtest.h>

// Saves identities on an in-memory file system. The power can fail after every single change.

#include <helpers/IdentityStore.h>   // the mock file system

struct IdentityFS : public MockFS {
  void mkdir(const char*) { }
};

#undef FILESYSTEM
#define FILESYSTEM IdentityFS
#define File MockFile

#include "../../src/helpers/IdentityStore.cpp"

// Only the storage part of the real identity.
namespace mesh {
Identity::Identity() { memset(pub_key, 0, sizeof(pub_key)); }
LocalIdentity::LocalIdentity() { memset(prv_key, 0, sizeof(prv_key)); }
bool LocalIdentity::readFrom(Stream& s) {
  return s.readBytes(pub_key, PUB_KEY_SIZE) == PUB_KEY_SIZE && s.readBytes(prv_key, PRV_KEY_SIZE) == PRV_KEY_SIZE;
}
bool LocalIdentity::writeTo(Stream& s) const {
  return s.write(pub_key, PUB_KEY_SIZE) == PUB_KEY_SIZE && s.write(prv_key, PRV_KEY_SIZE) == PRV_KEY_SIZE;
}
size_t LocalIdentity::writeTo(uint8_t* dest, size_t) {
  memcpy(dest, prv_key, PRV_KEY_SIZE);
  return PRV_KEY_SIZE;
}
void LocalIdentity::readFrom(const uint8_t* src, size_t) {
  memcpy(prv_key, src, PRV_KEY_SIZE);
  memset(pub_key, src[0], PUB_KEY_SIZE);
}
}

namespace {

const char MAIN_FILE[] = "/identity/_main.id";
const char TEMP_FILE[] = "/identity/_main.tmp";

mesh::LocalIdentity key(uint8_t value) {
  uint8_t prv[PRV_KEY_SIZE];
  memset(prv, value, sizeof(prv));
  mesh::LocalIdentity id;
  id.readFrom(prv, sizeof(prv));
  return id;
}

bool save(IdentityFS& fs, uint8_t value) { return IdentityStore(fs, "/identity").save("_main", key(value)); }

// The value of the stored key, or 0 when there is no complete one.
int stored(IdentityFS& fs) {
  mesh::LocalIdentity id;
  if (!IdentityStore(fs, "/identity").load("_main", id)) return 0;
  uint8_t prv[PRV_KEY_SIZE];
  id.writeTo(prv, sizeof(prv));
  for (uint8_t b : prv) if (b != prv[0] || b != id.pub_key[0]) return -1;
  return prv[0];
}

}

TEST(IdentityStore, SaveLeavesOneFile) {
  for (bool no_overwrite : {false, true}) {
    IdentityFS fs;
    fs.rename_fails_on_existing = no_overwrite;
    EXPECT_EQ(stored(fs), 0);
    EXPECT_TRUE(save(fs, 1));
    EXPECT_EQ(stored(fs), 1);
    EXPECT_TRUE(save(fs, 2));
    EXPECT_EQ(stored(fs), 2);
    EXPECT_EQ(fs.files.size(), 1u);
    EXPECT_EQ(fs.files.at(MAIN_FILE).size(), (size_t)PUB_KEY_SIZE + PRV_KEY_SIZE);   // format is unchanged
  }
}

TEST(IdentityStore, FailedSaveReturnsFalseAndKeepsTheOldKey) {
  for (int fault = 0; fault < 5; fault++) {
    SCOPED_TRACE(fault);
    IdentityFS fs;
    ASSERT_TRUE(save(fs, 1));
    if (fault == 0) fs.fail_open = true;
    if (fault == 1) fs.fail_writes = true;
    if (fault == 2) fs.write_budget = 40;
    if (fault == 3) fs.write_budget = PUB_KEY_SIZE + PRV_KEY_SIZE - 1;
    if (fault == 4) fs.fail_read_path = TEMP_FILE;   // cannot be checked
    EXPECT_FALSE(save(fs, 2));
    EXPECT_EQ(stored(fs), 1);
    EXPECT_EQ(fs.files.size(), 1u);
  }
}

TEST(IdentityStore, PowerLossKeepsACompleteKey) {
  for (bool no_overwrite : {false, true}) {
    int crashes = 0;
    for (int steps = 0; ; steps++) {
      SCOPED_TRACE(steps);
      IdentityFS fs;
      fs.rename_fails_on_existing = no_overwrite;
      ASSERT_TRUE(save(fs, 1));
      fs.steps_until_crash = steps;
      save(fs, 2);
      const bool crashed = fs.dead;
      fs.dead = false;
      fs.steps_until_crash = -1;

      const int now = stored(fs);
      ASSERT_TRUE(now == 1 || now == 2) << now;
      if (!crashed) { EXPECT_EQ(now, 2); break; }
      crashes++;

      // the next save may fail or lose power too
      IdentityFS again = fs;
      again.fail_writes = true;
      EXPECT_FALSE(save(again, 3));
      EXPECT_EQ(stored(again), now);
      for (int second = 0; second < 6; second++) {
        IdentityFS twice = fs;
        twice.steps_until_crash = second;
        save(twice, 3);
        twice.dead = false;
        twice.steps_until_crash = -1;
        ASSERT_EQ(stored(twice), now) << second;
      }
      EXPECT_TRUE(save(fs, 3));
      EXPECT_EQ(stored(fs), 3);
      EXPECT_EQ(fs.files.size(), 1u);
    }
    EXPECT_GT(crashes, PUB_KEY_SIZE + PRV_KEY_SIZE);
  }
}

TEST(IdentityStore, SavesTheDisplayName) {
  IdentityFS fs;
  IdentityStore store(fs, "/identity");
  EXPECT_TRUE(store.save("_main", key(1), "hill"));
  EXPECT_EQ(fs.files.at(MAIN_FILE).size(), (size_t)PUB_KEY_SIZE + PRV_KEY_SIZE + 32);

  mesh::LocalIdentity id;
  char name[32];
  EXPECT_TRUE(store.load("_main", id, name, sizeof(name)));
  EXPECT_STREQ(name, "hill");

  fs.write_budget = PUB_KEY_SIZE + PRV_KEY_SIZE + 3;   // the name does not fit
  EXPECT_FALSE(store.save("_main", key(2), "valley"));
  EXPECT_EQ(stored(fs), 1);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
