// Builds the firmware sources behind the CLI once for all tests in this folder.

#include <helpers/IdentityStore.h>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>

// Arduino core names that the native mocks do not have.
#define File MockFile
#define constrain(v, low, high) ((v) < (low) ? (low) : ((v) > (high) ? (high) : (v)))
using std::min;
static char* ltoa(long value, char* out, int) { sprintf(out, "%ld", value); return out; }

#include "helpers/TxtDataHelpers.cpp"
#include "helpers/AdvertDataHelpers.cpp"
#include "helpers/CommonGpsPrefs.cpp"
#include "helpers/CommonRadioPrefs.cpp"
#include "helpers/RegionMap.cpp"
#include "helpers/CommonCLI.cpp"
#include "cli_harness.h"

MockRadioDriver radio_driver;

// Keys and identities play no part in these tests.
uint16_t TransportKey::calcTransportCode(const mesh::Packet*) const { return 0; }
void TransportKeyStore::getAutoKeyFor(uint16_t, const char*, TransportKey&) { }
int TransportKeyStore::loadKeysFor(uint16_t, TransportKey*, int) { return 0; }

namespace mesh {
Identity::Identity() { }
LocalIdentity::LocalIdentity() { }
void LocalIdentity::readFrom(const uint8_t*, size_t) { }
size_t LocalIdentity::writeTo(uint8_t*, size_t) { return 0; }
bool LocalIdentity::validatePrivateKey(const uint8_t*) { return true; }
}

using cli_test::Node;

TEST(Cli, RadioCommandsStillWork) {
  Node node;
  EXPECT_EQ(node.run("set radio 869.618,62.5,8,8"), "OK - reboot to apply");
  EXPECT_EQ(node.prefs.sf, 8);
  EXPECT_EQ(node.saves, 1);
  EXPECT_EQ(node.run("tempradio 869.618,62.5,6,5,60"), "OK - temp params for 60 mins");
  EXPECT_EQ(node.temp_radio_mins, 60);
  EXPECT_EQ(node.run("sensor set gps on"), "ok");
  EXPECT_EQ(node.sensors.changes, 1);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
