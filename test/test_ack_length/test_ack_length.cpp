#include <gtest/gtest.h>

#include <vector>

#include "Dispatcher.cpp"
#include "Mesh.cpp"

// Keys play no part in these tests.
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

// Keeps what is queued for sending.
class TestPackets : public mesh::PacketManager {
public:
  mesh::Packet pool[4];
  int used = 0;
  std::vector<mesh::Packet*> sent;

  mesh::Packet* allocNew() override { return used < 4 ? &pool[used++] : NULL; }
  void free(mesh::Packet*) override { }
  void queueOutbound(mesh::Packet* packet, uint8_t, uint32_t) override { sent.push_back(packet); }
  mesh::Packet* getNextOutbound(uint32_t) override { return NULL; }
  int getOutboundCount(uint32_t) const override { return 0; }
  int getOutboundTotal() const override { return 0; }
  int getFreeCount() const override { return 4 - used; }
  mesh::Packet* getOutboundByIdx(int) override { return NULL; }
  mesh::Packet* removeOutboundByIdx(int) override { return NULL; }
  void queueInbound(mesh::Packet*, uint32_t) override { }
  mesh::Packet* getNextInbound(uint32_t) override { return NULL; }
};

class TestMesh : public mesh::Mesh {
public:
  TestMesh(TestRadio& radio, TestClock& clock, TestRng& rng, TestRtc& rtc, TestPackets& packets, TestTables& tables)
    : Mesh(radio, clock, rng, rtc, packets, tables) { }
  using Mesh::onRecvPacket;
  bool allowPacketForward(const mesh::Packet*) override { return true; }
  uint8_t getExtraAckTransmitCount() const override { return 1; }
};

struct AckLength : public testing::Test {
  TestRadio radio;
  TestClock clock;
  TestRng rng;
  TestRtc rtc;
  TestPackets packets;
  TestTables tables;
  TestMesh node{radio, clock, rng, rtc, packets, tables};
  uint8_t ack[255] = { 1, 2, 3, 4 };

  void forward(uint8_t len) {
    mesh::Packet packet;
    packet.header = ROUTE_TYPE_DIRECT | (PAYLOAD_TYPE_ACK << PH_TYPE_SHIFT);
    packet.setPathHashSizeAndCount(1, 1);
    packet.path[0] = node.self_id.pub_key[0];
    memcpy(packet.payload, ack, len);
    packet.payload_len = len;
    node.onRecvPacket(&packet);
  }
};

}

TEST_F(AckLength, CreatesAcksThatFit) {
  EXPECT_NE(node.createAck(ack, 4), nullptr);
  EXPECT_NE(node.createAck(ack, MAX_PACKET_PAYLOAD), nullptr);
  mesh::Packet* packet = node.createMultiAck(ack, MAX_PACKET_PAYLOAD - 1, 1);
  ASSERT_NE(packet, nullptr);
  EXPECT_EQ(packet->payload_len, MAX_PACKET_PAYLOAD);
}

TEST_F(AckLength, RejectsAcksThatDoNotFit) {
  EXPECT_EQ(node.createAck(ack, MAX_PACKET_PAYLOAD + 1), nullptr);
  EXPECT_EQ(node.createMultiAck(ack, MAX_PACKET_PAYLOAD, 1), nullptr);
  EXPECT_EQ(node.createMultiAck(ack, 255, 1), nullptr);
  EXPECT_EQ(packets.used, 0);   // no packet is taken from the pool
}

TEST_F(AckLength, ForwardsNormalAcksTwice) {
  forward(4);
  ASSERT_EQ(packets.sent.size(), 2u);
  EXPECT_EQ(packets.sent[0]->getPayloadType(), PAYLOAD_TYPE_MULTIPART);
  EXPECT_EQ(packets.sent[0]->payload_len, 5);
  EXPECT_EQ(packets.sent[1]->getPayloadType(), PAYLOAD_TYPE_ACK);
  EXPECT_EQ(memcmp(packets.sent[1]->payload, ack, 4), 0);
}

TEST_F(AckLength, ForwardsTheLongestAckOnce) {
  forward(MAX_PACKET_PAYLOAD);
  ASSERT_EQ(packets.sent.size(), 1u);
  EXPECT_EQ(packets.sent[0]->getPayloadType(), PAYLOAD_TYPE_ACK);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
