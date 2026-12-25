#include <gtest/gtest.h>

#define USE_LR2021   // also build the extra.sf command

// Power-safe /prefs.json, tested with the real node settings, CLI and one-time update steps on an
// in-memory file system. The power can fail after every single file system change.

#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string>

#include <helpers/IdentityStore.h>

// Arduino core names that the native mocks do not have.
#define File MockFile
#define constrain(v, low, high) ((v) < (low) ? (low) : ((v) > (high) ? (high) : (v)))
using std::min;
static char* ltoa(long value, char* out, int) { sprintf(out, "%ld", value); return out; }

#include "helpers/TxtDataHelpers.cpp"
#include "helpers/AdvertDataHelpers.cpp"
#include "helpers/DynamicConfigSerializer.cpp"
#include "helpers/CommonGpsPrefs.cpp"
#include "helpers/CommonRadioPrefs.cpp"
#include "helpers/RegionMap.cpp"
#include "helpers/CommonCLI.cpp"
#include "FilterPrefs.h"

MockRadioDriver radio_driver;

// The STM32WL gain step is a separate patch, so these tests also build without it.
#ifdef FILTER_PREFS_V_STM32WL_RX_GAIN
constexpr bool HAS_GAIN_STEP = true;
#else
constexpr bool HAS_GAIN_STEP = false;
#endif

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

namespace {

class TestBoard : public mesh::MainBoard {
public:
  float adc_multiplier = 0;
  int fem_rx_gain = -1;
  KeyValueStore* prefs = nullptr;

  bool setAdcMultiplier(float m) override { adc_multiplier = m; return true; }
  bool handleCommand(const char* command, uint32_t, char* reply) override {   // as on the boards with a FEM
    if (memcmp(command, "set radio.fem.rxgain ", 21) != 0) return false;
    fem_rx_gain = strcmp(&command[21], "on") == 0;
    prefs->setByKey("fem_rxgain", fem_rx_gain ? "1" : "0");
    strcpy(reply, "OK");
    return true;
  }
  uint16_t getBattMilliVolts() override { return 4000; }
  const char* getManufacturerName() const override { return "test"; }
  void reboot() override { }
  uint8_t getStartupReason() const override { return 0; }
};

class TestClock : public mesh::RTCClock {
public:
  uint32_t getCurrentTime() override { return 1; }
  void setCurrentTime(uint32_t) override { }
};

// One boot of a repeater: the settings part of MyMesh::begin() on an STM32WL board.
class Node : public CommonCLICallbacks {
  MockFS* _fs;
  TestClock clock;
  SensorManager sensors;
  TransportKeyStore keys;
  RegionMap regions;
  ClientACL acl;
  mesh::LocalIdentity id;

public:
  TestBoard board;
  NodePrefs prefs;
  FilterPrefs filter;
  CommonCLI cli;
  int tx_power = -1, rx_gain = -1, side_sf = -1;   // last value put in use, -1 = none
  int advert_timer_starts = 0, flood_advert_timer_starts = 0;

  // Everything that a save would store.
  std::string stored() {
    std::string text;
    MockFile f;
    f.data = &text;
    prefs.saveSerial(f);
    return text;
  }

  explicit Node(MockFS& fs)
    : _fs(&fs), regions(keys), cli(board, clock, sensors, regions, acl, &prefs, this) {
    board.prefs = prefs.getCustom();
    prefs.sf = 8;   // build defaults
    prefs.cr = 8;
    prefs.freq = 869.618f;
    prefs.bw = 62.5f;
    prefs.flood_max_advert = 8;
    prefs.rx_boosted_gain = 1;
    strcpy(prefs.node_name, "default");
  }

  void boot() {
    cli.loadPrefs(_fs);
    filter.begin(_fs);
    if (cli.prefsReadFailed()) filter.readFailed = true;
    filter.applyFloodMaxAdvert(_fs, prefs.flood_max_advert, [this]() { return cli.savePrefs(_fs); });
#ifdef FILTER_PREFS_V_STM32WL_RX_GAIN
    if (!filter.floodMaxAdvertPending()) {
      filter.applySTM32WLRxGain(_fs, prefs.rx_boosted_gain, [this]() { return cli.savePrefs(_fs); });
    }
#endif
  }

  std::string run(const char* command) {
    char line[160], reply[160] = "";
    strcpy(line, command);
    cli.handleCommand(0, line, reply);
    return reply;
  }

  void savePrefs() override { cli.savePrefs(_fs); }
  const char* getFirmwareVer() override { return ""; }
  const char* getBuildDate() override { return ""; }
  const char* getRole() override { return ""; }
  bool formatFileSystem() override { return false; }
  void sendSelfAdvertisement(int, bool) override { }
  void updateAdvertTimer() override { advert_timer_starts++; }
  void updateFloodAdvertTimer() override { flood_advert_timer_starts++; }
  bool configSideDetectors(const uint8_t sf[], uint8_t num, float) override { side_sf = num ? sf[0] : 0; return true; }
  void setLoggingOn(bool) override { }
  void eraseLogFile() override { }
  void dumpLogFile() override { }
  void setTxPower(int8_t dbm) override { tx_power = dbm; }
  bool setRxBoostedGain(bool on) override { rx_gain = on; return true; }
  void formatNeighborsReply(char*) override { }
  void formatStatsReply(char*) override { }
  void formatRadioStatsReply(char*) override { }
  void formatPacketStatsReply(char*) override { }
  mesh::LocalIdentity& getSelfId() override { return id; }
  void saveIdentity(const mesh::LocalIdentity&) override { }
  void clearStats() override { }
  void applyTempRadioParams(float, float, uint8_t, uint8_t, int) override { }
};

void powerOn(MockFS& fs) {
  fs.dead = false;
  fs.steps_until_crash = -1;
}

// A node on SF6 with values that need escaping. gain and filter_version choose the update to test.
MockFS savedNode(uint8_t gain, uint8_t flood_max_advert, int filter_version, bool no_overwrite) {
  MockFS fs;
  fs.rename_fails_on_existing = no_overwrite;
  Node node(fs);
  node.prefs.sf = 6;
  node.prefs.rx_boosted_gain = gain;
  node.prefs.flood_max_advert = flood_max_advert;
  strcpy(node.prefs.node_name, "hill \"north\"");
  strcpy(node.prefs.owner_info, "line 1\nline 2");
  EXPECT_TRUE(node.cli.savePrefs(&fs));
  fs.files[FILTER_PREFS_FILE] = "{f_ver:" + std::to_string(filter_version) + "}";
  return fs;
}

void expectSavedNode(const Node& node) {
  EXPECT_EQ(node.prefs.sf, 6);
  EXPECT_STREQ(node.prefs.node_name, "hill \"north\"");
  EXPECT_STREQ(node.prefs.owner_info, "line 1\nline 2");
}

}  // namespace

TEST(NodePrefsFile, SaveLeavesOneCompleteFile) {
  for (bool no_overwrite : {false, true}) {
    MockFS fs = savedNode(1, 3, 4, no_overwrite);
    Node node(fs);
    node.boot();
    expectSavedNode(node);
    EXPECT_EQ(node.run("set flood.max 20"), "OK");
    EXPECT_EQ(fs.files.count(NODE_PREFS_TMP), 0u);
    EXPECT_EQ(fs.files.count(NODE_PREFS_BACKUP), 0u);

    Node after(fs);
    after.boot();
    expectSavedNode(after);
    EXPECT_EQ(after.prefs.flood_max, 20);
  }
}

TEST(NodePrefsFile, PowerLossDuringUpdateKeepsThePreset) {
  for (bool no_overwrite : {false, true}) {
    for (int version : {2, 3}) {
      const MockFS before = savedNode(0, 8, version, no_overwrite);
      int crashes = 0;
      for (int steps = 0; ; steps++) {
        MockFS fs = before;
        fs.steps_until_crash = steps;
        Node update(fs);
        update.boot();
        const bool crashed = fs.dead;
        powerOn(fs);

        Node after(fs);
        after.boot();
        expectSavedNode(after);
        EXPECT_EQ(after.prefs.rx_boosted_gain, HAS_GAIN_STEP ? 1 : 0) << steps;
        EXPECT_EQ(after.prefs.flood_max_advert, version == 2 ? 3 : 8) << steps;
        EXPECT_EQ(after.filter.version, FILTER_PREFS_VERSION) << steps;

        Node later(fs);   // what the second boot stored
        later.cli.loadPrefs(&fs);
        expectSavedNode(later);
        EXPECT_EQ(later.prefs.rx_boosted_gain, HAS_GAIN_STEP ? 1 : 0) << steps;
        if (HasFailure()) return;
        if (!crashed) break;
        crashes++;
      }
      if (version == 2 || HAS_GAIN_STEP) EXPECT_GT(crashes, 500);   // every byte, create, remove and rename
    }
  }
}

TEST(NodePrefsFile, SecondPowerLossDuringRecoveryKeepsThePreset) {
  const MockFS before = savedNode(0, 8, 2, true);
  MockFS probe = before;
  probe.steps_until_crash = 1000000;
  Node(probe).boot();
  const int total = 1000000 - probe.steps_until_crash;

  // The last changes are the renames and the version marker. Interrupt the recovery from each.
  for (int first = 0; first <= total; first += (first < 5 || first > total - 260) ? 1 : 50) {
    for (int second = 0; second < 12; second++) {
      MockFS fs = before;
      fs.steps_until_crash = first;
      Node(fs).boot();
      powerOn(fs);
      fs.steps_until_crash = second;
      Node(fs).boot();
      powerOn(fs);
      Node after(fs);
      after.boot();
      expectSavedNode(after);
      EXPECT_EQ(after.prefs.rx_boosted_gain, HAS_GAIN_STEP ? 1 : 0);
      if (HasFailure()) { ADD_FAILURE() << first << " then " << second; return; }
    }
  }
}

TEST(NodePrefsFile, FailedSaveKeepsTheOldFileAndTellsTheOperator) {
  const MockFS before = savedNode(1, 3, 4, false);
  const std::string stored = before.files.at(NODE_PREFS_FILE);
  for (int fault = 0; fault < 4; fault++) {
    MockFS fs = before;
    Node node(fs);
    node.boot();
    if (fault == 0) fs.fail_open = true;
    if (fault == 1) fs.write_budget = 6;
    if (fault == 2) fs.write_budget = (int)stored.size();   // one byte short of the longer new file
    if (fault == 3) fs.fail_rename = true;
    EXPECT_EQ(node.run("set flood.max 20").rfind("Error: could not save", 0), 0u) << fault;
    EXPECT_EQ(fs.files[NODE_PREFS_FILE], stored) << fault;
    EXPECT_EQ(fs.files.count(NODE_PREFS_TMP), 0u) << fault;

    fs.fail_open = fs.fail_rename = false;
    fs.write_budget = -1;
    EXPECT_EQ(node.run("set flood.max 21"), "OK") << fault;
  }
}

TEST(NodePrefsFile, FailedUpdateSaveIsRetriedOnTheNextBoot) {
  MockFS fs = savedNode(0, 8, 2, false);
  const std::string stored = fs.files[NODE_PREFS_FILE];
  fs.fail_rename = true;
  Node failed(fs);
  failed.boot();
  EXPECT_EQ(fs.files[NODE_PREFS_FILE], stored);
  EXPECT_EQ(failed.filter.version, 2);

  fs.fail_rename = false;
  Node retry(fs);
  retry.boot();
  expectSavedNode(retry);
  EXPECT_EQ(retry.prefs.rx_boosted_gain, HAS_GAIN_STEP ? 1 : 0);
  EXPECT_EQ(retry.prefs.flood_max_advert, 3);
  EXPECT_EQ(retry.filter.version, FILTER_PREFS_VERSION);
}

TEST(NodePrefsFile, UnreadableFileIsLeftAloneUntilItCanBeRead) {
  MockFS fs = savedNode(0, 8, 2, false);
  const auto stored = fs.files;
  fs.fail_read_path = NODE_PREFS_FILE;
  Node blind(fs);
  blind.boot();
  EXPECT_TRUE(blind.cli.prefsReadFailed());
  EXPECT_EQ(fs.files, stored);   // no save and no version marker
  EXPECT_EQ(blind.run("set flood.max 20").rfind("Error: could not save", 0), 0u);
  EXPECT_EQ(fs.files, stored);

  fs.fail_read_path = "";
  Node after(fs);
  after.boot();
  expectSavedNode(after);
  EXPECT_EQ(after.prefs.rx_boosted_gain, HAS_GAIN_STEP ? 1 : 0);
  EXPECT_EQ(after.prefs.flood_max_advert, 3);
  EXPECT_EQ(after.filter.version, FILTER_PREFS_VERSION);
}

TEST(NodePrefsFile, DamagedFileIsReplacedOnlyByTheOperator) {
  MockFS fs = savedNode(0, 3, 3, false);
  fs.files[NODE_PREFS_FILE].resize(200);
  const auto stored = fs.files;
  Node node(fs);
  node.boot();
  EXPECT_TRUE(node.cli.prefsReadFailed());
  EXPECT_EQ(fs.files, stored);

  EXPECT_EQ(node.run("set flood.max 20"), "OK");
  Node after(fs);
  after.boot();
  EXPECT_FALSE(after.cli.prefsReadFailed());
  EXPECT_EQ(after.prefs.flood_max, 20);
}

TEST(NodePrefsFile, UnreadableLegacyFileIsNotHiddenByDefaults) {
  MockFS fs;
  fs.files["/com_prefs"] = std::string(295, '\1');
  fs.fail_read_path = "/com_prefs";
  Node node(fs);
  node.boot();
  EXPECT_EQ(fs.files.count(NODE_PREFS_FILE), 0u);

  fs.fail_read_path = "";
  Node after(fs);
  after.boot();
  EXPECT_FALSE(after.cli.prefsReadFailed());
  EXPECT_EQ(fs.files.count(NODE_PREFS_FILE), 1u);
}

TEST(NodePrefsFile, FailedSaveUndoesTheCommand) {
  const char* commands[] = {
    "set radio 868.1,125,9,5", "set radio.rxgain off", "set radio.fem.rxgain on", "set tx 5", "set af 2",
    "set int.thresh 3", "set cad on", "set rxdelay 3", "set agc.reset.interval 40", "set path.hash.mode 2",
    "set multi.acks 1", "set txdelay 1", "set direct.txdelay 1", "set allow.read.only on",
    "set flood.advert.interval 100", "set advert.interval 120", "set advert.loc prefs", "set guest.password g1",
    "set ro.password r1", "password p1", "set name new", "set repeat off", "set lat 56.9", "set lon 24.1",
    "set flood.max.unscoped 9", "set flood.max.advert 9", "set flood.max 9", "set owner.info me",
    "set loop.detect strict", "set freq 868.2", "set adc.multiplier 1.5",
  };
  for (bool no_overwrite : {false, true}) {
    for (const char* command : commands) {
      SCOPED_TRACE(command);
      MockFS fs = savedNode(1, 3, 4, no_overwrite);
      Node node(fs);
      node.boot();
      const std::string before = node.stored();
      const std::string file = fs.files.at(NODE_PREFS_FILE);

      fs.fail_open = true;
      EXPECT_EQ(node.run(command), "Error: could not save, the old setting is kept");
      EXPECT_EQ(node.stored(), before);
      EXPECT_EQ(fs.files.at(NODE_PREFS_FILE), file);
      EXPECT_FALSE(node.prefs.isDirty());

      fs.fail_open = false;
      node.cli.savePrefs(&fs);   // a later save does not store it
      EXPECT_EQ(fs.files.at(NODE_PREFS_FILE), before);

      EXPECT_NE(node.run(command).rfind("Error", 0), 0u);   // a retry is saved
      EXPECT_NE(node.stored(), before);
      EXPECT_EQ(fs.files.at(NODE_PREFS_FILE), node.stored());
    }
  }
}

TEST(NodePrefsFile, FailedSavePutsTheOldValuesBackInUse) {
  MockFS fs = savedNode(1, 3, 4, false);
  Node node(fs);
  node.boot();
  ASSERT_EQ(node.run("set tx 20"), "OK");
  ASSERT_EQ(node.run("set adc.multiplier 1.25").rfind("OK", 0), 0u);
  ASSERT_EQ(node.run("set radio.fem.rxgain on"), "OK");

  fs.fail_open = true;
  node.run("set tx 5");
  node.run("set adc.multiplier 1.5");
  node.run("set radio.fem.rxgain off");
  node.run("set radio.rxgain off");
  EXPECT_EQ(node.tx_power, 20);
  EXPECT_FLOAT_EQ(node.board.adc_multiplier, 1.25f);
  EXPECT_EQ(node.board.fem_rx_gain, 1);
  EXPECT_EQ(node.rx_gain, 1);
}

TEST(NodePrefsFile, LaterSaveDoesNotStoreAFailedRadioChange) {
  for (bool no_overwrite : {false, true}) {
    MockFS fs = savedNode(1, 3, 4, no_overwrite);
    Node node(fs);
    node.boot();
    fs.fail_open = true;
    node.run("set radio 869.618,125,8,8");
    fs.fail_open = false;
    EXPECT_EQ(node.run("set flood.max 20"), "OK");
    Node after(fs);
    after.boot();
    expectSavedNode(after);
    EXPECT_FLOAT_EQ(after.prefs.bw, 62.5f);
    EXPECT_EQ(after.prefs.flood_max, 20);
  }
}

// A file system that cannot remove the main file, or rename over it.
struct StuckMainFile : MockFS {
  bool remove(const char* name) { return strcmp(name, NODE_PREFS_FILE) != 0 && MockFS::remove(name); }
};

TEST(NodePrefsFile, BackupStaysUntilItIsRestored) {
  StuckMainFile fs;
  fs.rename_fails_on_existing = true;
  fs.files[NODE_PREFS_FILE] = "{name:\"incomplete\",";
  fs.files[NODE_PREFS_BACKUP] = "{name:\"hill\",f_adv_int:72}";
  const std::string backup = fs.files[NODE_PREFS_BACKUP];
  NodePrefs prefs;
  EXPECT_EQ(node_prefs_file::load(&fs, prefs), node_prefs_file::LoadResult::UNREADABLE);   // blocks saves
  EXPECT_STREQ(prefs.node_name, "hill");
  EXPECT_EQ(prefs.flood_advert_interval, 72);
  EXPECT_EQ(fs.files[NODE_PREFS_BACKUP], backup);

  MockFS& repaired = fs;
  NodePrefs after;
  EXPECT_EQ(node_prefs_file::load(&repaired, after), node_prefs_file::LoadResult::LOADED);
  EXPECT_EQ(fs.files[NODE_PREFS_FILE], backup);
  EXPECT_EQ(fs.files.count(NODE_PREFS_BACKUP), 0u);
}

TEST(NodePrefsFile, NoSaveWhileTheBackupIsNotRestored) {
  MockFS fs = savedNode(1, 3, 4, true);
  fs.files[NODE_PREFS_BACKUP] = fs.files[NODE_PREFS_FILE];
  fs.files[NODE_PREFS_FILE].resize(100);
  fs.fail_rename = true;
  Node node(fs);
  node.boot();
  expectSavedNode(node);
  fs.fail_rename = false;
  const auto files = fs.files;
  EXPECT_EQ(node.run("set flood.max 20").rfind("Error: could not save", 0), 0u);
  EXPECT_EQ(fs.files, files);

  Node after(fs);
  after.boot();
  expectSavedNode(after);
  EXPECT_EQ(after.run("set flood.max 20"), "OK");
}

TEST(NodePrefsFile, DamagedFileLeavesNothingInARestoredBackup) {
  MockFS fs;
  fs.rename_fails_on_existing = true;
  fs.files[NODE_PREFS_FILE] = "{name:\"incomplete\",f_adv_int:72,";
  fs.files[NODE_PREFS_BACKUP] = "{name:\"hill\"}";
  NodePrefs prefs;
  prefs.flood_advert_interval = 49;
  EXPECT_EQ(node_prefs_file::load(&fs, prefs), node_prefs_file::LoadResult::LOADED);
  EXPECT_STREQ(prefs.node_name, "hill");
  EXPECT_EQ(prefs.flood_advert_interval, 49);
}

TEST(NodePrefsFile, BootAndQueriesDoNotWrite) {
  MockFS fs = savedNode(1, 3, 4, true);
  fs.steps_until_crash = 0;   // the first change would end the test
  Node node(fs);
  node.boot();
  node.run("get radio");
  EXPECT_FALSE(fs.dead);
}

TEST(NodePrefsFile, AdvertTimerRestartsOnlyForASavedChange) {
  MockFS fs = savedNode(1, 3, 4, false);
  Node node(fs);
  node.boot();
  ASSERT_EQ(node.run("set flood.advert.interval 72"), "OK");
  ASSERT_EQ(node.run("set advert.interval 120"), "OK");
  EXPECT_EQ(node.flood_advert_timer_starts, 1);
  EXPECT_EQ(node.advert_timer_starts, 1);

  EXPECT_EQ(node.run("set flood.advert.interval 72"), "OK");   // no change
  EXPECT_EQ(node.run("set advert.interval 120"), "OK");
  fs.fail_open = true;
  EXPECT_EQ(node.run("set flood.advert.interval 100").rfind("Error", 0), 0u);
  EXPECT_EQ(node.run("set advert.interval 180").rfind("Error", 0), 0u);
  EXPECT_EQ(node.flood_advert_timer_starts, 1);
  EXPECT_EQ(node.advert_timer_starts, 1);

  fs.fail_open = false;   // a retry, and turning it off
  EXPECT_EQ(node.run("set flood.advert.interval 100"), "OK");
  EXPECT_EQ(node.run("set advert.interval 0"), "OK");
  EXPECT_EQ(node.flood_advert_timer_starts, 2);
  EXPECT_EQ(node.advert_timer_starts, 2);
}

TEST(NodePrefsFile, RepeatedValuesDoNotWrite) {
  for (const char* command : {"set flood.max 17", "set flood.advert.interval 72", "set radio 869.618,62.5,8,8",
                              "set radio.rxgain on", "set name hill", "set lat 56.95"}) {
    SCOPED_TRACE(command);
    MockFS fs = savedNode(1, 3, 4, true);
    Node node(fs);
    node.boot();
    ASSERT_EQ(node.run(command).rfind("OK", 0), 0u);
    fs.steps_until_crash = 0;   // any change trips the mock
    EXPECT_EQ(node.run(command).rfind("OK", 0), 0u);
    EXPECT_FALSE(fs.dead);
  }
}

// The comparison before a save must never stand in for a save that is needed.
TEST(NodePrefsFile, StoredFileThatDiffersIsReplaced) {
  const MockFS before = savedNode(1, 3, 4, false);
  const std::string stored = before.files.at(NODE_PREFS_FILE);
  for (int kind = 0; kind < 5; kind++) {
    SCOPED_TRACE(kind);
    MockFS fs = before;
    Node node(fs);
    node.boot();
    std::string& file = fs.files[NODE_PREFS_FILE];
    if (kind == 0) file.resize(file.size() - 1);      // damaged after the boot
    if (kind == 1) file += "}";
    if (kind == 2) file.clear();
    if (kind == 3) fs.files.erase(NODE_PREFS_FILE);
    if (kind == 4) { file[1] ^= 1; fs.fail_read_path = NODE_PREFS_FILE; }   // cannot be opened now
    EXPECT_TRUE(node.cli.savePrefs(&fs));
    EXPECT_EQ(fs.files[NODE_PREFS_FILE], stored);
  }
}

TEST(NodePrefsFile, ExtraSfDoesNotDependOnStorage) {
  MockFS fs = savedNode(1, 3, 4, false);
  Node node(fs);
  node.boot();
  const auto files = fs.files;
  fs.fail_open = true;
  EXPECT_EQ(node.run("set extra.sf 10"), "OK - extra SFs set until reboot");
  EXPECT_EQ(node.side_sf, 10);
  EXPECT_EQ(node.run("get extra.sf"), "10");
  EXPECT_EQ(fs.files, files);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
