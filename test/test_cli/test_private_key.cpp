#include "cli_harness.h"

namespace {

struct KeyNode : public cli_test::Node {
  bool storage_ok = true;
  int attempts = 0;
  bool trySaveIdentity(const mesh::LocalIdentity&) override { attempts++; return storage_ok; }
};

const std::string SET_KEY = "set prv.key " + std::string(PRV_KEY_SIZE * 2, 'a');

}

TEST(PrivateKey, ReportsASavedKey) {
  KeyNode node;
  EXPECT_EQ(node.run(SET_KEY).rfind("OK, reboot to apply! New pubkey: ", 0), 0u);
  EXPECT_EQ(node.attempts, 1);
}

TEST(PrivateKey, ReportsAFailedSave) {
  KeyNode node;
  node.storage_ok = false;
  EXPECT_EQ(node.run(SET_KEY), "Error: could not save, the old key is kept");
  EXPECT_EQ(node.attempts, 1);
}
