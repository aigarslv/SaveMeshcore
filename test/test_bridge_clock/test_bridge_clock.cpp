#include <gtest/gtest.h>

#include <Arduino.h>

class NativeBridgeFS {
public:
  bool mkdir(const char*) { return true; }
};
#define FILESYSTEM NativeBridgeFS

#include "helpers/bridges/BridgeBase.cpp"

namespace {

constexpr uint32_t NRF52_RAW_MILLIS_WRAP = 4194304000UL;

class TestClock : public mesh::MillisecondClock {
public:
  unsigned long getMillis() override { return now; }

  uint32_t now = 0;
};

class TestRTC : public mesh::RTCClock {
public:
  uint32_t getCurrentTime() override { return 0; }
  void setCurrentTime(uint32_t) override {}
};

class TestPacketManager : public mesh::PacketManager {
public:
  mesh::Packet* allocNew() override { return nullptr; }
  void free(mesh::Packet*) override { freed = true; }
  void queueOutbound(mesh::Packet*, uint8_t, uint32_t) override {}
  mesh::Packet* getNextOutbound(uint32_t) override { return nullptr; }
  int getOutboundCount(uint32_t) const override { return 0; }
  int getOutboundTotal() const override { return 0; }
  int getFreeCount() const override { return 0; }
  mesh::Packet* getOutboundByIdx(int) override { return nullptr; }
  mesh::Packet* removeOutboundByIdx(int) override { return nullptr; }
  void queueInbound(mesh::Packet* packet, uint32_t scheduled_for) override {
    queued = packet;
    scheduled = scheduled_for;
  }
  mesh::Packet* getNextInbound(uint32_t now) override {
    if (!queued || (int32_t)(scheduled - now) > 0) return nullptr;
    mesh::Packet* packet = queued;
    queued = nullptr;
    return packet;
  }

  mesh::Packet* queued = nullptr;
  uint32_t scheduled = 0;
  bool freed = false;
};

class TestBridge : public BridgeBase {
public:
  TestBridge(mesh::PacketManager* manager, mesh::MillisecondClock& clock,
             mesh::RTCClock* rtc)
      : BridgeBase(nullptr, manager, clock, rtc) {}

  void begin() override { _initialized = true; }
  void end() override { _initialized = false; }
  void loop() override {}
  void sendPacket(mesh::Packet*) override {}
  void onPacketReceived(mesh::Packet*) override {}
  void queueForTest(mesh::Packet* packet, uint16_t delay) {
    queueReceivedPacket(packet, delay);
  }
};

TEST(BridgeClock, ProducerAndDispatcherUseSameMonotonicClockAcrossNrf52Wrap) {
  constexpr uint16_t bridge_delay = 500;
  TestClock clock;
  TestRTC rtc;
  TestPacketManager manager;
  TestBridge bridge(&manager, clock, &rtc);
  bridge.begin();

  // ArduinoMillis is still monotonic here, while raw nRF52 millis() has wrapped to 10.
  clock.now = NRF52_RAW_MILLIS_WRAP + 10;
  mesh::Packet packet{};
  bridge.queueForTest(&packet, bridge_delay);

  ASSERT_EQ(manager.queued, &packet);
  EXPECT_EQ(manager.scheduled, NRF52_RAW_MILLIS_WRAP + 510);
  EXPECT_EQ(manager.getNextInbound(clock.getMillis()), nullptr);

  // Scheduling with wrapped raw millis() would look about 28 hours in the future
  // to this monotonic consumer.
  const uint32_t old_raw_schedule = 10 + bridge_delay;
  EXPECT_GT((int32_t)(old_raw_schedule - clock.getMillis()), 0);

  clock.now += bridge_delay;
  EXPECT_EQ(manager.getNextInbound(clock.getMillis()), &packet);
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
