#include <gtest/gtest.h>

#include <string.h>

#include "../../examples/simple_repeater/ReplyPath.h"

namespace {

struct Result {
  bool ok;
  uint8_t path_len = 0xFF;
  uint8_t path[MAX_PATH_SIZE];
};

Result read(uint8_t path_len, size_t len) {
  uint8_t data[1 + MAX_PATH_SIZE];
  for (size_t i = 0; i < sizeof(data); i++) data[i] = i;
  data[0] = path_len;

  Result r;
  memset(r.path, 0, sizeof(r.path));
  r.ok = savemesh::readReplyPath(r.path, r.path_len, data, len);
  return r;
}

}

TEST(ReplyPath, ReadsValidPaths) {
  EXPECT_TRUE(read(0, 1).ok);        // no hops
  EXPECT_TRUE(read(64, 1).ok);       // no hops, 2 byte hashes
  EXPECT_TRUE(read(64, 1 + 64).ok);

  Result r = read(0x40 | 3, 1 + 6);  // 3 hops of 2 bytes
  ASSERT_TRUE(r.ok);
  EXPECT_EQ(r.path_len, 0x43);
  EXPECT_EQ(r.path[0], 1);
  EXPECT_EQ(r.path[5], 6);
  EXPECT_EQ(r.path[6], 0);
}

TEST(ReplyPath, RejectsInvalidLengths) {
  EXPECT_FALSE(read(0, 0).ok);
  EXPECT_FALSE(read(3, 1 + 2).ok);
  EXPECT_FALSE(read(0x40 | 3, 1 + 5).ok);
  EXPECT_FALSE(read(0x80 | 3, 1 + 8).ok);
  EXPECT_FALSE(read(0xC0, 1 + 8).ok);       // reserved hash size
  EXPECT_EQ(read(3, 1 + 2).path_len, 0xFF);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
