#include <gtest/gtest.h>

#include "Dispatcher.cpp"
#include "Mesh.cpp"

// Keys play no part in these tests. The peer secret is set by the test.
namespace mesh {
Identity::Identity() { memset(pub_key, 0, sizeof(pub_key)); }
bool Identity::verify(const uint8_t*, const uint8_t*, int) const { return false; }
LocalIdentity::LocalIdentity() { }
void LocalIdentity::sign(uint8_t*, const uint8_t*, int) const { }
void LocalIdentity::calcSharedSecret(uint8_t*, const uint8_t*) const { }
}

namespace {

class TestClock : public mesh::MillisecondClock {
public:
  unsigned long getMillis() override { return 1; }
};

class TestRtc : public mesh::RTCClock {
public:
  uint32_t getCurrentTime() override { return 1; }
  void setCurrentTime(uint32_t) override { }
};

class TestRng : public mesh::RNG {
public:
  void random(uint8_t* dest, size_t size) override { memset(dest, 0, size); }
};

class TestRadio : public mesh::Radio {
public:
  int recvRaw(uint8_t*, int) override { return 0; }
  uint32_t getEstAirtimeFor(int) override { return 1; }
  float packetScore(float, int) override { return 1.0f; }
  bool startSendRaw(const uint8_t*, int) override { return true; }
  bool isSendComplete() override { return true; }
  void onSendFinished() override { }
  bool isInRecvMode() const override { return true; }
};

class TestTables : public mesh::MeshTables {
public:
  bool wasSeen(const mesh::Packet*) override { return false; }
  void markSeen(const mesh::Packet*) override { }
  void clear(const mesh::Packet*) override { }
};

class TestPackets : public mesh::PacketManager {
public:
  mesh::Packet pool[4];
  int used = 0;

  mesh::Packet* allocNew() override { return used < 4 ? &pool[used++] : NULL; }
  void free(mesh::Packet*) override { }
  void queueOutbound(mesh::Packet*, uint8_t, uint32_t) override { }
  mesh::Packet* getNextOutbound(uint32_t) override { return NULL; }
  int getOutboundCount(uint32_t) const override { return 0; }
  int getOutboundTotal() const override { return 0; }
  int getFreeCount() const override { return 4 - used; }
  mesh::Packet* getOutboundByIdx(int) override { return NULL; }
  mesh::Packet* removeOutboundByIdx(int) override { return NULL; }
  void queueInbound(mesh::Packet*, uint32_t) override { }
  mesh::Packet* getNextInbound(uint32_t) override { return NULL; }
};

// One known peer. Records what the repeater would store from a PATH packet.
class TestMesh : public mesh::Mesh {
public:
  TestMesh(TestRadio& radio, TestClock& clock, TestRng& rng, TestRtc& rtc, TestPackets& packets, TestTables& tables)
    : Mesh(radio, clock, rng, rtc, packets, tables) {
    for (int i = 0; i < PUB_KEY_SIZE; i++) secret[i] = i + 1;
  }
  using Mesh::onRecvPacket;

  uint8_t secret[PUB_KEY_SIZE];
  int calls = 0;
  uint8_t got_path_len = 0xFF;
  uint8_t got_path[MAX_PATH_SIZE];
  uint8_t got_extra_type = 0xFF;
  uint8_t got_extra_len = 0xFF;

  bool allowPacketForward(const mesh::Packet*) override { return true; }
  int searchPeersByHash(const uint8_t*) override { return 1; }
  void getPeerSharedSecret(uint8_t* dest, int) override { memcpy(dest, secret, PUB_KEY_SIZE); }
  bool onPeerPathRecv(mesh::Packet*, int, const uint8_t*, uint8_t* path, uint8_t path_len,
                      uint8_t extra_type, uint8_t*, uint8_t extra_len) override {
    calls++;
    got_path_len = path_len;
    memset(got_path, 0, sizeof(got_path));
    memcpy(got_path, path, (path_len & 63) * ((path_len >> 6) + 1));
    got_extra_type = extra_type;
    got_extra_len = extra_len;
    return false;
  }
};

struct PathLength : public testing::Test {
  TestRadio radio;
  TestClock clock;
  TestRng rng;
  TestRtc rtc;
  TestPackets packets;
  TestTables tables;
  TestMesh node{radio, clock, rng, rtc, packets, tables};

  // Sends a PATH packet whose decrypted data is 'plain' ('len' bytes, a multiple of 16).
  // Bytes after the ones set here are zero.
  void receive(const uint8_t* plain, int len) {
    mesh::Packet packet;
    packet.header = ROUTE_TYPE_DIRECT | (PAYLOAD_TYPE_PATH << PH_TYPE_SHIFT);
    packet.path_len = 0;
    packet.payload[0] = node.self_id.pub_key[0];   // destination hash: this node
    packet.payload[1] = 0x42;                      // source hash: any
    int n = mesh::Utils::encryptThenMAC(node.secret, &packet.payload[2], plain, len);
    packet.payload_len = 2 + n;
    node.onRecvPacket(&packet);
  }
};

}

TEST_F(PathLength, AcceptsAPathWithNoHops) {
  uint8_t plain[16] = { 0x00, 0x00 };   // path length 0, extra type 0
  receive(plain, 16);
  ASSERT_EQ(node.calls, 1);
  EXPECT_EQ(node.got_path_len, 0);
  EXPECT_EQ(node.got_extra_len, 14);
}

TEST_F(PathLength, AcceptsAPathAndKeepsItsBytes) {
  // two hops of 2 bytes, then the extra type (upper bits are ignored)
  uint8_t plain[16] = { 0x42, 1, 2, 3, 4, 0xF5 };
  receive(plain, 16);
  ASSERT_EQ(node.calls, 1);
  EXPECT_EQ(node.got_path_len, 0x42);
  EXPECT_EQ(memcmp(node.got_path, plain + 1, 4), 0);
  EXPECT_EQ(node.got_extra_type, 5);
  EXPECT_EQ(node.got_extra_len, 10);
}

TEST_F(PathLength, AcceptsAPathThatEndsWithTheLastByte) {
  // 14 hops fill bytes 1..14, the extra type is byte 15
  uint8_t plain[16] = { 14 };
  for (int i = 1; i <= 14; i++) plain[i] = i;
  plain[15] = 7;
  receive(plain, 16);
  ASSERT_EQ(node.calls, 1);
  EXPECT_EQ(node.got_extra_type, 7);
  EXPECT_EQ(node.got_extra_len, 0);
}

TEST_F(PathLength, RejectsAPathWithNoRoomForTheExtraType) {
  // 15 hops fill bytes 1..15, so the extra type would be read from outside the data
  uint8_t plain[16] = { 15 };
  receive(plain, 16);
  EXPECT_EQ(node.calls, 0);
}

TEST_F(PathLength, RejectsAPathLongerThanTheData) {
  // 63 hops claimed, 14 bytes of data left
  uint8_t plain[16] = { 63 };
  receive(plain, 16);
  EXPECT_EQ(node.calls, 0);
}

TEST_F(PathLength, RejectsALongPathOfLargeHashes) {
  // 8 hops of 2 bytes = 16 bytes, but only 15 follow the length byte
  uint8_t plain[16] = { 0x40 | 8 };
  receive(plain, 16);
  EXPECT_EQ(node.calls, 0);
}

TEST_F(PathLength, AcceptsTheSamePathWhenTheDataIsLongerEnough) {
  uint8_t plain[32] = { 0x40 | 8 };
  for (int i = 1; i <= 16; i++) plain[i] = i;
  plain[17] = 3;
  receive(plain, 32);
  ASSERT_EQ(node.calls, 1);
  EXPECT_EQ(node.got_path_len, 0x48);
  EXPECT_EQ(memcmp(node.got_path, plain + 1, 16), 0);
  EXPECT_EQ(node.got_extra_type, 3);
  EXPECT_EQ(node.got_extra_len, 14);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
