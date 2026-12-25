#include <gtest/gtest.h>

#include "Dispatcher.cpp"

namespace {

class TestClock : public mesh::MillisecondClock {
public:
  unsigned long getMillis() override { return now; }
  unsigned long now = 1;
};

class TestRadio : public mesh::Radio {
public:
  int recvRaw(uint8_t* bytes, int) override {
    if (!deliver_packet) return 0;
    deliver_packet = false;
    bytes[0] = ROUTE_TYPE_DIRECT | (PAYLOAD_TYPE_GRP_TXT << PH_TYPE_SHIFT);
    bytes[1] = 0;   // no path
    return 2;
  }
  uint32_t getEstAirtimeFor(int) override { return 10; }
  float packetScore(float, int) override { return 1.0f; }
  bool startSendRaw(const uint8_t*, int) override { return true; }
  bool isSendComplete() override { return true; }
  void onSendFinished() override {}
  bool resetAGC() override {
    reset_attempts++;
    return reset_succeeds;
  }
  bool isInRecvMode() const override { return true; }
  float getLastRSSI() const override { return -100.0f; }
  float getLastSNR() const override { return 5.0f; }

  bool deliver_packet = false;
  bool reset_succeeds = false;
  int reset_attempts = 0;
};

class TestPacketManager : public mesh::PacketManager {
public:
  mesh::Packet* allocNew() override {
    packet = mesh::Packet{};
    return &packet;
  }
  void free(mesh::Packet*) override {}
  void queueOutbound(mesh::Packet*, uint8_t, uint32_t) override {}
  mesh::Packet* getNextOutbound(uint32_t) override { return nullptr; }
  int getOutboundCount(uint32_t) const override { return 0; }
  int getOutboundTotal() const override { return 0; }
  int getFreeCount() const override { return 1; }
  mesh::Packet* getOutboundByIdx(int) override { return nullptr; }
  mesh::Packet* removeOutboundByIdx(int) override { return nullptr; }
  void queueInbound(mesh::Packet*, uint32_t) override {}
  mesh::Packet* getNextInbound(uint32_t) override { return nullptr; }

private:
  mesh::Packet packet{};
};

class TestDispatcher : public mesh::Dispatcher {
public:
  TestDispatcher(mesh::Radio& radio, mesh::MillisecondClock& clock, mesh::PacketManager& manager)
    : Dispatcher(radio, clock, manager) {}

protected:
  mesh::DispatcherAction onRecvPacket(mesh::Packet*) override { return ACTION_RELEASE; }
  int getAGCResetInterval() const override { return 100; }
};

TEST(DispatcherAGC, RecordsOnlySuccessfulResetAttempts) {
  TestClock clock;
  TestRadio radio;
  TestPacketManager manager;
  TestDispatcher dispatcher(radio, clock, manager);
  dispatcher.begin();

  dispatcher.loop();   // t=1: first attempt fails
  ASSERT_EQ(radio.reset_attempts, 1);

  clock.now = 3;
  radio.deliver_packet = true;
  dispatcher.loop();   // recent reception makes the next attempt depend on the forced-reset timestamp

  clock.now = 101;
  dispatcher.loop();   // futureMillis() uses a strict "has passed" comparison
  EXPECT_EQ(radio.reset_attempts, 1);

  radio.reset_succeeds = true;
  clock.now = 102;
  dispatcher.loop();   // failed t=1 reset was not recorded, so this forced retry runs
  ASSERT_EQ(radio.reset_attempts, 2);

  clock.now = 104;
  radio.deliver_packet = true;
  dispatcher.loop();

  clock.now = 203;
  dispatcher.loop();   // successful t=102 reset was recorded, so recent RX suppresses this attempt
  EXPECT_EQ(radio.reset_attempts, 2);
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
