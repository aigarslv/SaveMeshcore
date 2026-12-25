#include <gtest/gtest.h>

#include "../mocks/Identity.h"   // native mock: mesh::Identity and PUB_KEY_SIZE

#ifndef MAX_PATH_SIZE
#define MAX_PATH_SIZE 64
#endif

#include <helpers/ClientACL.h>

static ClientInfo adminClient() {
  ClientInfo c{};
  c.permissions = PERM_ACL_ADMIN;
  c.out_path_len = OUT_PATH_UNKNOWN;
  return c;
}

static ClientInfo subscriber() {
  ClientInfo c{};
  c.permissions = PERM_ACL_READ_ONLY;
  c.extra.sensor.scope_region_id = 7;
  c.extra.sensor.min_deltas_len = 3;
  c.extra.sensor.expiry_timestamp = 1000;
  return c;
}

TEST(ClientSavedAccess, IdenticalStateMatches) {
  ClientInfo a = adminClient();
  ClientInfo b = adminClient();
  a.shared_secret[0] = b.shared_secret[0] = 0x33;

  EXPECT_TRUE(a.hasSameSavedAccess(b));
  EXPECT_TRUE(b.hasSameSavedAccess(a));
}

TEST(ClientSavedAccess, TransientAndPathFieldsDoNotMatter) {
  ClientInfo a = adminClient();
  ClientInfo b = adminClient();
  a.last_timestamp = 1;
  b.last_timestamp = 999;
  a.last_activity = 2;
  b.last_activity = 888;
  a.extra.room.pending_ack = 11;
  b.extra.room.pending_ack = 22;
  a.extra.room.push_failures = 1;
  b.extra.room.push_failures = 9;
  a.out_path_len = 2;
  b.out_path_len = OUT_PATH_UNKNOWN;
  a.out_path[63] = 0x20;
  b.out_path[63] = 0x40;

  EXPECT_TRUE(a.hasSameSavedAccess(b));
}

TEST(ClientSavedAccess, AccessChangesMatter) {
  ClientInfo base = adminClient();
  base.shared_secret[7] = 0x30;
  base.shared_login = false;

  ClientInfo other = base;
  other.id.pub_key[0] ^= 0xFF;
  EXPECT_FALSE(base.hasSameSavedAccess(other));

  other = base;
  other.permissions = PERM_ACL_READ_WRITE;
  EXPECT_FALSE(base.hasSameSavedAccess(other));

  other = base;
  other.shared_login = true;
  EXPECT_FALSE(base.hasSameSavedAccess(other));

  other = base;
  other.shared_secret[7] ^= 0xFF;
  EXPECT_FALSE(base.hasSameSavedAccess(other));
}

TEST(ClientSavedAccess, NewAdminStateDiffersFromEmptySlot) {
  ClientInfo before{};             // freshly putClient(): no permissions yet
  before.out_path_len = OUT_PATH_UNKNOWN;
  ClientInfo after = before;
  after.permissions = PERM_ACL_ADMIN;
  after.shared_secret[0] = 0x42;

  EXPECT_FALSE(after.hasSameSavedAccess(before));
}

TEST(TelemetrySubscriber, CandidateSubscription) {
  ClientInfo c = subscriber();
  EXPECT_TRUE(c.hasTelemetrySubscription());
}

TEST(TelemetrySubscriber, ValidSubscriber) {
  ClientInfo c = subscriber();
  EXPECT_TRUE(c.isUsableTelemetrySubscriber(999, true));
  EXPECT_TRUE(c.isUsableTelemetrySubscriber(1000, true));  // expiry is inclusive
  EXPECT_FALSE(c.expireTelemetrySubscription(1000));
  EXPECT_TRUE(c.hasTelemetrySubscription());
}

TEST(TelemetrySubscriber, ExpiredSubscriberIsClearedInMemory) {
  ClientInfo c = subscriber();
  c.extra.sensor.push_tag = 0x12345678;
  c.extra.sensor.min_deltas[0] = 0x42;
  c.extra.sensor.prev_telem[0] = 0x24;

  EXPECT_TRUE(c.expireTelemetrySubscription(1001));
  EXPECT_EQ(c.extra.sensor.scope_region_id, 0);
  EXPECT_EQ(c.extra.sensor.push_tag, 0u);
  EXPECT_EQ(c.extra.sensor.expiry_timestamp, 0u);
  EXPECT_EQ(c.extra.sensor.min_deltas_len, 0);
  EXPECT_EQ(c.permissions, PERM_ACL_READ_ONLY);
  EXPECT_EQ(c.extra.sensor.min_deltas[0], 0x42);
  EXPECT_EQ(c.extra.sensor.prev_telem[0], 0x24);
  EXPECT_FALSE(c.hasTelemetrySubscription());
  EXPECT_FALSE(c.expireTelemetrySubscription(1002));
}

TEST(TelemetrySubscriber, NoSubscription) {
  ClientInfo c{};
  EXPECT_FALSE(c.hasTelemetrySubscription());
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(0, true));
}

TEST(TelemetrySubscriber, DeletedClient) {
  ClientInfo c = subscriber();
  c.permissions = 0;
  EXPECT_FALSE(c.hasTelemetrySubscription());
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(999, true));
}

TEST(TelemetrySubscriber, NoScopeRegion) {
  ClientInfo c = subscriber();
  c.extra.sensor.scope_region_id = 0;
  EXPECT_FALSE(c.hasTelemetrySubscription());
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(999, true));
}

TEST(TelemetrySubscriber, NoMinimumDeltas) {
  ClientInfo c = subscriber();
  c.extra.sensor.min_deltas_len = 0;
  EXPECT_FALSE(c.hasTelemetrySubscription());
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(999, true));
}

TEST(TelemetrySubscriber, UnknownRegionDoesNotClearValidSubscription) {
  ClientInfo c = subscriber();
  EXPECT_TRUE(c.hasTelemetrySubscription());
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(999, false));
  EXPECT_FALSE(c.expireTelemetrySubscription(999));
  EXPECT_TRUE(c.hasTelemetrySubscription());
  EXPECT_EQ(c.extra.sensor.scope_region_id, 7);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}