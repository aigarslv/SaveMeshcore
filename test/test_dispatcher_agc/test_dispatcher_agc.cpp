#include <gtest/gtest.h>

#include "Dispatcher.cpp"

namespace {

constexpr unsigned long RESET_INTERVAL_MS = 500000;
constexpr unsigned long RETRY_MS = 5000;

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
  uint32_t getEstAirtimeFor(int) override { return estimated_airtime; }
  float packetScore(float, int) override { return 1.0f; }
  bool startSendRaw(const uint8_t*, int) override {
    send_started = true;
    return true;
  }
  bool isSendComplete() override { return send_complete; }
  void onSendFinished() override {}
  mesh::AGCResetResult resetAGC() override {
    reset_attempts++;
    return reset_result;
  }
  bool isInRecvMode() const override { return !send_started; }
  float getLastRSSI() const override { return -100.0f; }
  float getLastSNR() const override { return 5.0f; }

  bool deliver_packet = false;
  mesh::AGCResetResult reset_result = mesh::AGCResetResult::FAILED;
  bool send_started = false;
  bool send_complete = false;
  uint32_t estimated_airtime = 10;
  int reset_attempts = 0;
};

class TestPacketManager : public mesh::PacketManager {
public:
  mesh::Packet* allocNew() override {
    packet = mesh::Packet{};
    return &packet;
  }
  void free(mesh::Packet*) override {
    if (outbound_total > 0) outbound_total--;
  }
  void queueOutbound(mesh::Packet*, uint8_t, uint32_t) override {
    outbound_ready = true;
    outbound_total++;
  }
  mesh::Packet* getNextOutbound(uint32_t) override {
    if (!outbound_ready) return nullptr;
    outbound_ready = false;
    packet = mesh::Packet{};
    return &packet;
  }
  int getOutboundCount(uint32_t) const override { return outbound_ready ? 1 : 0; }
  int getOutboundTotal() const override { return outbound_total; }
  int getFreeCount() const override { return 1; }
  mesh::Packet* getOutboundByIdx(int) override { return nullptr; }
  mesh::Packet* removeOutboundByIdx(int) override { return nullptr; }
  void queueInbound(mesh::Packet*, uint32_t) override {}
  mesh::Packet* getNextInbound(uint32_t) override { return nullptr; }

  void setQueued(bool queued) {
    outbound_ready = false;   // queued for the AGC policy, but not due for checkSend()
    outbound_total = queued ? 1 : 0;
  }

  void setDueOutbound() {
    outbound_ready = true;
    outbound_total = 1;
  }

private:
  mesh::Packet packet{};
  bool outbound_ready = false;
  int outbound_total = 0;
};

class TestDispatcher : public mesh::Dispatcher {
public:
  TestDispatcher(mesh::Radio& radio, mesh::MillisecondClock& clock,
                 mesh::PacketManager& manager)
    : Dispatcher(radio, clock, manager) {}

  uint8_t failureCount() const { return getAGCResetFailureCount(); }
  bool retryPending() const { return isAGCResetRetryPending(); }

protected:
  mesh::DispatcherAction onRecvPacket(mesh::Packet*) override { return ACTION_RELEASE; }
  int getAGCResetInterval() const override { return RESET_INTERVAL_MS; }
};

TEST(DispatcherAGC, FailedResetRetriesAfterFiveSecondsAndSuccessClearsRetry) {
  TestClock clock;
  TestRadio radio;
  TestPacketManager manager;
  TestDispatcher dispatcher(radio, clock, manager);
  dispatcher.begin();

  dispatcher.loop();   // t=1: first attempt fails
  ASSERT_EQ(radio.reset_attempts, 1);
  EXPECT_EQ(dispatcher.failureCount(), 1);
  EXPECT_TRUE(dispatcher.retryPending());

  clock.now = 2;
  radio.deliver_packet = true;
  dispatcher.loop();   // recent reception must not suppress a pending retry

  clock.now = 1 + RETRY_MS;
  dispatcher.loop();   // futureMillis() uses a strict "has passed" comparison
  EXPECT_EQ(radio.reset_attempts, 1);

  radio.reset_result = mesh::AGCResetResult::SUCCEEDED;
  clock.now++;
  dispatcher.loop();
  ASSERT_EQ(radio.reset_attempts, 2);
  EXPECT_EQ(dispatcher.failureCount(), 0);
  EXPECT_FALSE(dispatcher.retryPending());

  clock.now += RETRY_MS + 1;
  dispatcher.loop();   // success restored the normal 500-second cadence
  EXPECT_EQ(radio.reset_attempts, 2);
}

TEST(DispatcherAGC, FailedResetExhaustsThreeFastRetriesThenRestartsLater) {
  TestClock clock;
  TestRadio radio;
  TestPacketManager manager;
  TestDispatcher dispatcher(radio, clock, manager);
  dispatcher.begin();

  dispatcher.loop();   // initial failure schedules fast retry 1
  ASSERT_EQ(radio.reset_attempts, 1);
  EXPECT_EQ(dispatcher.failureCount(), 1);
  EXPECT_TRUE(dispatcher.retryPending());

  for (uint8_t retry = 1; retry <= agc_retry::MAX_FAST_RETRIES; retry++) {
    clock.now += RETRY_MS + 1;
    dispatcher.loop();
    ASSERT_EQ(radio.reset_attempts, 1 + retry);
    if (retry < agc_retry::MAX_FAST_RETRIES) {
      EXPECT_EQ(dispatcher.failureCount(), 1 + retry);
      EXPECT_TRUE(dispatcher.retryPending());
    }
  }

  EXPECT_EQ(dispatcher.failureCount(), 0);
  EXPECT_FALSE(dispatcher.retryPending());

  clock.now += RETRY_MS + 1;
  dispatcher.loop();   // exhaustion restored the 500-second cadence
  EXPECT_EQ(radio.reset_attempts, 4);

  clock.now += RESET_INTERVAL_MS - RETRY_MS - 2;
  radio.deliver_packet = true;
  dispatcher.loop();   // receive just before the normal reset deadline
  const unsigned long quiet_deferral = clock.now + 2;
  clock.now = quiet_deferral;
  dispatcher.loop();   // normal cadence obeys recent-RX suppression again
  EXPECT_EQ(radio.reset_attempts, 4);
  EXPECT_EQ(dispatcher.failureCount(), 0);
  EXPECT_FALSE(dispatcher.retryPending());

  clock.now += RESET_INTERVAL_MS + 1;
  dispatcher.loop();   // quiet normal attempt may start a new bounded sequence
  ASSERT_EQ(radio.reset_attempts, 5);
  EXPECT_EQ(dispatcher.failureCount(), 1);
  EXPECT_TRUE(dispatcher.retryPending());

  clock.now += RETRY_MS + 1;
  dispatcher.loop();
  EXPECT_EQ(radio.reset_attempts, 6);
  EXPECT_EQ(dispatcher.failureCount(), 2);
}

TEST(DispatcherAGC, DeferredResetKeepsNormalCadenceAndDoesNotRecordSuccess) {
  TestClock clock;
  TestRadio radio;
  TestPacketManager manager;
  TestDispatcher dispatcher(radio, clock, manager);
  radio.reset_result = mesh::AGCResetResult::DEFERRED;
  dispatcher.begin();

  dispatcher.loop();
  ASSERT_EQ(radio.reset_attempts, 1);

  clock.now = 1 + RETRY_MS + 1;
  dispatcher.loop();   // reservation refusal must not enter fast retry
  EXPECT_EQ(radio.reset_attempts, 1);

  clock.now = RESET_INTERVAL_MS - 100;
  radio.deliver_packet = true;
  dispatcher.loop();

  clock.now = 1 + RESET_INTERVAL_MS;
  dispatcher.loop();   // strict normal deadline: not yet
  EXPECT_EQ(radio.reset_attempts, 1);

  clock.now++;
  dispatcher.loop();   // no success was recorded, so recent RX cannot suppress the forced retry
  EXPECT_EQ(radio.reset_attempts, 2);
}

TEST(DispatcherAGC, DeferredResetPreservesPendingFailedRetry) {
  TestClock clock;
  TestRadio radio;
  TestPacketManager manager;
  TestDispatcher dispatcher(radio, clock, manager);
  dispatcher.begin();

  dispatcher.loop();   // t=1: an attempted reset fails
  ASSERT_EQ(radio.reset_attempts, 1);
  ASSERT_EQ(dispatcher.failureCount(), 1);
  ASSERT_TRUE(dispatcher.retryPending());

  radio.reset_result = mesh::AGCResetResult::DEFERRED;
  clock.now = 1 + RETRY_MS + 1;
  dispatcher.loop();   // maintenance reservation is refused
  ASSERT_EQ(radio.reset_attempts, 2);
  EXPECT_EQ(dispatcher.failureCount(), 1);
  EXPECT_TRUE(dispatcher.retryPending());

  clock.now += RETRY_MS;
  dispatcher.loop();   // the existing retry remains pending at the strict 5-second deadline
  EXPECT_EQ(radio.reset_attempts, 2);

  radio.reset_result = mesh::AGCResetResult::SUCCEEDED;
  clock.now++;
  dispatcher.loop();
  ASSERT_EQ(radio.reset_attempts, 3);
  EXPECT_EQ(dispatcher.failureCount(), 0);
  EXPECT_FALSE(dispatcher.retryPending());

  clock.now += RETRY_MS + 1;
  dispatcher.loop();   // success clears the pending retry
  EXPECT_EQ(radio.reset_attempts, 3);
}

TEST(DispatcherAGC, QuietChannelDeferralKeepsNormalCadence) {
  TestClock clock;
  TestRadio radio;
  TestPacketManager manager;
  TestDispatcher dispatcher(radio, clock, manager);
  radio.reset_result = mesh::AGCResetResult::SUCCEEDED;
  dispatcher.begin();

  dispatcher.loop();
  ASSERT_EQ(radio.reset_attempts, 1);

  clock.now = RESET_INTERVAL_MS - 1;
  radio.deliver_packet = true;
  dispatcher.loop();

  clock.now = RESET_INTERVAL_MS + 2;
  dispatcher.loop();   // recent RX defers the normally scheduled reset
  ASSERT_EQ(radio.reset_attempts, 1);

  clock.now += RETRY_MS + 1;
  dispatcher.loop();   // an ordinary deferral must not enter fast retry
  EXPECT_EQ(radio.reset_attempts, 1);

  clock.now = 2 * RESET_INTERVAL_MS + 2;
  dispatcher.loop();   // strict normal deadline: not yet
  EXPECT_EQ(radio.reset_attempts, 1);

  clock.now++;
  dispatcher.loop();
  EXPECT_EQ(radio.reset_attempts, 2);
}

TEST(DispatcherAGC, QueuedTransmitDeferralKeepsNormalCadence) {
  TestClock clock;
  TestRadio radio;
  TestPacketManager manager;
  TestDispatcher dispatcher(radio, clock, manager);
  radio.reset_result = mesh::AGCResetResult::SUCCEEDED;
  manager.setQueued(true);
  dispatcher.begin();

  dispatcher.loop();
  ASSERT_EQ(radio.reset_attempts, 0);

  clock.now = 1 + RETRY_MS + 1;
  dispatcher.loop();
  EXPECT_EQ(radio.reset_attempts, 0);

  manager.setQueued(false);
  clock.now += RETRY_MS + 1;
  dispatcher.loop();   // an ordinary deferral must not enter fast retry
  EXPECT_EQ(radio.reset_attempts, 0);

  clock.now = 1 + RESET_INTERVAL_MS;
  dispatcher.loop();   // strict normal deadline: not yet
  EXPECT_EQ(radio.reset_attempts, 0);

  clock.now++;
  dispatcher.loop();
  EXPECT_EQ(radio.reset_attempts, 1);
}

TEST(DispatcherAGC, FailedResetQueuedTransmitRetainsRetryCadence) {
  TestClock clock;
  TestRadio radio;
  TestPacketManager manager;
  TestDispatcher dispatcher(radio, clock, manager);
  dispatcher.begin();

  dispatcher.loop();   // t=1: first attempt fails
  ASSERT_EQ(radio.reset_attempts, 1);
  ASSERT_EQ(dispatcher.failureCount(), 1);
  ASSERT_TRUE(dispatcher.retryPending());

  manager.setQueued(true);
  clock.now = 1 + RETRY_MS + 1;
  dispatcher.loop();   // queued TX blocks the pending failed-reset retry
  ASSERT_EQ(radio.reset_attempts, 1);
  EXPECT_EQ(dispatcher.failureCount(), 1);
  EXPECT_TRUE(dispatcher.retryPending());

  manager.setQueued(false);
  radio.reset_result = mesh::AGCResetResult::SUCCEEDED;
  clock.now += RETRY_MS;
  dispatcher.loop();   // strict retry deadline: not yet
  EXPECT_EQ(radio.reset_attempts, 1);

  clock.now++;
  dispatcher.loop();
  EXPECT_EQ(radio.reset_attempts, 2);
  EXPECT_EQ(dispatcher.failureCount(), 0);
  EXPECT_FALSE(dispatcher.retryPending());
}

TEST(DispatcherAGC, PendingRetryDoesNotRunDuringActiveTransmit) {
  TestClock clock;
  TestRadio radio;
  TestPacketManager manager;
  TestDispatcher dispatcher(radio, clock, manager);
  radio.estimated_airtime = 10000;   // TX timeout remains later than the AGC retry
  dispatcher.begin();

  dispatcher.loop();   // t=1: first attempt fails
  ASSERT_EQ(radio.reset_attempts, 1);

  manager.setDueOutbound();
  clock.now = 2;
  dispatcher.loop();
  ASSERT_TRUE(radio.send_started);
  ASSERT_EQ(radio.reset_attempts, 1);

  clock.now = 1 + RETRY_MS + 1;
  dispatcher.loop();   // active TX returns before the due retry
  EXPECT_EQ(radio.reset_attempts, 1);
  EXPECT_EQ(dispatcher.failureCount(), 1);
  EXPECT_TRUE(dispatcher.retryPending());
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
