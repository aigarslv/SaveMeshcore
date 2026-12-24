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

TEST(ClientPersistedState, IdenticalStateMatches) {
  ClientInfo a = adminClient();
  ClientInfo b = adminClient();
  a.out_path_len = b.out_path_len = 2;
  a.out_path[0] = b.out_path[0] = 0x11;
  a.out_path[63] = b.out_path[63] = 0x22;
  a.shared_secret[0] = b.shared_secret[0] = 0x33;
  a.extra.room.sync_since = b.extra.room.sync_since = 1234;

  EXPECT_TRUE(a.hasSamePersistedState(b));
  EXPECT_TRUE(b.hasSamePersistedState(a));
}

TEST(ClientPersistedState, TransientFieldsDoNotMatter) {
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

  EXPECT_TRUE(a.hasSamePersistedState(b));
}

TEST(ClientPersistedState, EveryPersistedFieldMatters) {
  ClientInfo base = adminClient();
  base.out_path_len = 3;
  base.out_path[0] = 0x10;
  base.out_path[63] = 0x20;   // the whole out_path array is written to flash
  base.shared_secret[7] = 0x30;
  base.extra.room.sync_since = 100;
  base.shared_login = false;

  ClientInfo other = base;
  other.id.pub_key[0] ^= 0xFF;
  EXPECT_FALSE(base.hasSamePersistedState(other));

  other = base;
  other.permissions = PERM_ACL_READ_WRITE;
  EXPECT_FALSE(base.hasSamePersistedState(other));

  other = base;
  other.shared_login = true;
  EXPECT_FALSE(base.hasSamePersistedState(other));

  other = base;
  other.extra.room.sync_since++;
  EXPECT_FALSE(base.hasSamePersistedState(other));

  other = base;
  other.out_path_len = 2;
  EXPECT_FALSE(base.hasSamePersistedState(other));

  other = base;
  other.out_path[63] ^= 0xFF;
  EXPECT_FALSE(base.hasSamePersistedState(other));

  other = base;
  other.shared_secret[7] ^= 0xFF;
  EXPECT_FALSE(base.hasSamePersistedState(other));
}

TEST(ClientPersistedState, RepeatedAdminLoginDoesNotScheduleSave) {
  ClientInfo before = adminClient();
  ClientInfo after = before;
  after.last_timestamp = 123;       // transient changes are expected
  after.last_activity = 456;

  EXPECT_FALSE(ClientACL::shouldSaveAfterLogin(true, before, after));
}

TEST(ClientPersistedState, NewAdminClientSchedulesSave) {
  ClientInfo before{};             // freshly putClient(): no permissions yet
  before.out_path_len = OUT_PATH_UNKNOWN;
  ClientInfo after = before;
  after.permissions = PERM_ACL_ADMIN;
  after.shared_secret[0] = 0x42;

  EXPECT_TRUE(ClientACL::shouldSaveAfterLogin(true, before, after));
}

TEST(ClientPersistedState, ChangedAdminStateSchedulesSave) {
  ClientInfo before = adminClient();
  before.out_path_len = 2;
  ClientInfo after = before;
  after.out_path_len = OUT_PATH_UNKNOWN;  // flood login path change

  EXPECT_TRUE(ClientACL::shouldSaveAfterLogin(true, before, after));
}

TEST(ClientPersistedState, SharedLoginsNeverScheduleSave) {
  ClientInfo before = adminClient();
  ClientInfo after = before;
  after.permissions = PERM_ACL_GUEST;
  after.shared_login = true;

  EXPECT_FALSE(ClientACL::shouldSaveAfterLogin(false, before, after));
}

TEST(TelemetrySubscriber, ValidSubscriber) {
  ClientInfo c = subscriber();
  EXPECT_TRUE(c.isUsableTelemetrySubscriber(999, true));
  EXPECT_TRUE(c.isUsableTelemetrySubscriber(1000, true));  // expiry is inclusive
}

TEST(TelemetrySubscriber, ExpiredSubscriber) {
  ClientInfo c = subscriber();
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(1001, true));
}

TEST(TelemetrySubscriber, NoSubscription) {
  ClientInfo c{};
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(0, true));
}

TEST(TelemetrySubscriber, DeletedClient) {
  ClientInfo c = subscriber();
  c.permissions = 0;
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(999, true));
}

TEST(TelemetrySubscriber, NoScopeRegion) {
  ClientInfo c = subscriber();
  c.extra.sensor.scope_region_id = 0;
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(999, true));
}

TEST(TelemetrySubscriber, NoMinimumDeltas) {
  ClientInfo c = subscriber();
  c.extra.sensor.min_deltas_len = 0;
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(999, true));
}

TEST(TelemetrySubscriber, UnknownRegion) {
  ClientInfo c = subscriber();
  EXPECT_FALSE(c.isUsableTelemetrySubscriber(999, false));
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}