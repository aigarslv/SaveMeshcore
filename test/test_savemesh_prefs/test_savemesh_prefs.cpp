#include <gtest/gtest.h>

#include "FilterPrefs.h"

// The filter settings live in /savemesh_prefs, separate from MeshCore's own
// /prefs.json. These tests cover first boot, migration from older SaveMeshcore
// builds, coexistence with stock firmware, and damaged files.

static std::string& sidecar(MockFS& fs) { return fs.files[FILTER_PREFS_FILE]; }

TEST(FilterPrefs, FreshDeviceGetsDefaultsAndWritesFile) {
  MockFS fs;
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_1byte, 1);
  EXPECT_EQ(p.filter_data, 1);
  EXPECT_EQ(p.filter_public, 0);
  EXPECT_EQ(sidecar(fs), "{f_1byte:1,f_data:1,f_public:0,f_ver:2,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150,fl_st:10,fl_sm:60,f_led:0}");
}

TEST(FilterPrefs, StockPrefsWithoutFilterKeysKeepDefaults) {
  MockFS fs;
  fs.files["/prefs.json"] = "{name:\"x\",repeat:{disable:0,f_max:64,loop:0},radio:{freq:869.5}}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_1byte, 1);
  EXPECT_EQ(p.filter_data, 1);
  EXPECT_EQ(p.filter_public, 0);
}

TEST(FilterPrefs, MigratesSettingsSavedByOlderBuilds) {
  MockFS fs;
  fs.files["/prefs.json"] = "{name:\"x\",repeat:{disable:0,loop:0,f_data:0,f_1byte:0},room:{rd_only:1}}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_data, 0);
  EXPECT_EQ(p.filter_1byte, 1);
  EXPECT_EQ(p.filter_public, 0);   // older builds had no Public filter

  FilterPrefs again;               // the next boot reads the new file
  again.begin(&fs);
  EXPECT_EQ(again.filter_data, 0);
  EXPECT_EQ(again.filter_1byte, 1);
}

TEST(FilterPrefs, SidecarWinsOverRewrittenStockPrefs) {
  // Stock firmware rewrote /prefs.json without our keys; the sidecar keeps the choice.
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:0,f_data:0,f_public:1,f_ver:2}";
  fs.files["/prefs.json"] = "{repeat:{loop:0}}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_data, 0);
  EXPECT_EQ(p.filter_public, 1);
}

TEST(FilterPrefs, SaveAndReloadRoundTrip) {
  MockFS fs;
  FilterPrefs p;
  p.begin(&fs);
  p.filter_1byte = 0;
  p.filter_data = 0;
  p.filter_public = 1;
  ASSERT_TRUE(p.save(&fs));
  EXPECT_EQ(sidecar(fs), "{f_1byte:0,f_data:0,f_public:1,f_ver:2,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150,fl_st:10,fl_sm:60,f_led:0}");

  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.filter_1byte, 0);
  EXPECT_EQ(q.filter_data, 0);
  EXPECT_EQ(q.filter_public, 1);
}

TEST(FilterPrefs, OldSidecarWithoutVersionForcesOneByteOnOnce) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:0,f_data:0,f_public:1}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_1byte, 1);
  EXPECT_EQ(p.filter_data, 0);
  EXPECT_EQ(p.filter_public, 1);
  EXPECT_EQ(sidecar(fs), "{f_1byte:1,f_data:0,f_public:1,f_ver:2,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150,fl_st:10,fl_sm:60,f_led:0}");
}

TEST(FilterPrefs, OneByteOffSurvivesRebootAfterMigration) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:0,f_data:1,f_public:0}";
  FilterPrefs p;
  p.begin(&fs);
  ASSERT_EQ(p.filter_1byte, 1);
  p.filter_1byte = 0;
  ASSERT_TRUE(p.save(&fs));
  for (int boot = 0; boot < 3; boot++) {
    FilterPrefs q;
    q.begin(&fs);
    EXPECT_EQ(q.filter_1byte, 0);
  }
}

TEST(FilterPrefs, CurrentVersionKeepsSavedOff) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:0,f_data:1,f_public:0,f_ver:2}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_1byte, 0);
}

TEST(FilterPrefs, MissingKeyKeepsItsDefault) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_ver:2}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_1byte, 1);
  EXPECT_EQ(p.filter_data, 1);
  EXPECT_EQ(p.filter_public, 0);
}

TEST(FilterPrefs, NonBooleanValuesAreNormalised) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:7,f_data:0,f_public:200,f_ver:2}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_1byte, 1);
  EXPECT_EQ(p.filter_data, 0);
  EXPECT_EQ(p.filter_public, 1);
}

TEST(FilterPrefs, DamagedFilesNeverCrashAndStayBoolean) {
  for (const char* contents : {"", "{}", "garbage", "{f_1byte:1,f_da", "{{{{{{{{{{{{{{{{{{{{",
                               "{f_1byte:-5,f_data:abc}", "}}}}", "{f_1byte:1,f_data:0,f_public:1,}"}) {
    MockFS fs;
    fs.files[FILTER_PREFS_FILE] = contents;
    FilterPrefs p;
    p.begin(&fs);
    EXPECT_LE(p.filter_1byte, 1) << contents;
    EXPECT_LE(p.filter_data, 1) << contents;
    EXPECT_LE(p.filter_public, 1) << contents;
  }
}

TEST(FilterPrefs, ReportsFailedSave) {
  MockFS fs;
  FilterPrefs p;
  p.begin(&fs);
  fs.fail_writes = true;
  p.filter_data = 0;
  EXPECT_FALSE(p.save(&fs));
}

TEST(FilterLed, DefaultsToOffOnFreshInstall) {
  MockFS fs;
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_led, 0);
}

TEST(FilterLed, MissingKeyInExistingFileMeansOff) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_data:1,f_public:0,f_ver:3}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_led, 0);
}

TEST(FilterLed, OnRoundTripsThroughSaveAndBegin) {
  MockFS fs;
  FilterPrefs p;
  p.begin(&fs);
  p.filter_led = 1;
  ASSERT_TRUE(p.save(&fs));
  EXPECT_NE(sidecar(fs).find(",f_led:1}"), std::string::npos);
  FilterPrefs again;
  again.begin(&fs);
  EXPECT_EQ(again.filter_led, 1);
}

TEST(FilterLed, UnknownValueIsSanitisedToOff) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_ver:3,f_led:7}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_led, 0);
}

TEST(FilterLed, MissingKeyIsOff) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_ver:3}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_led, 0);
}

TEST(FilterLed, FailedSaveKeepsOldFile) {
  MockFS fs;
  FilterPrefs p;
  p.begin(&fs);
  const std::string before = sidecar(fs);
  fs.fail_writes = true;
  p.filter_led = 1;
  EXPECT_FALSE(p.save(&fs));
  EXPECT_EQ(sidecar(fs), before);
  fs.fail_writes = false;
  FilterPrefs again;
  again.begin(&fs);
  EXPECT_EQ(again.filter_led, 0);
}

// Mirrors the MyMesh boot sequence: FilterPrefs::begin, then the node-prefs step.
static uint8_t bootAdvert(MockFS& fs, FilterPrefs& p, uint8_t& flood_max_advert, bool* saved = nullptr) {
  p.begin(&fs);
  p.applyFloodMaxAdvert(&fs, flood_max_advert, [&]() {
    if (saved) *saved = true;
    return true;
  });
  return flood_max_advert;
}

TEST(FloodMaxAdvert, FailedVersionWriteOnlySavesAChangedCapOnce) {
  for (uint8_t initial : {0, 1, 2, 3, 12}) {
    MockFS fs;
    const std::string v2 = "{f_ver:2,f_public:1,f_adv:72}";
    fs.files[FILTER_PREFS_FILE] = v2;
    uint8_t cap = initial;
    fs.fail_open = true;  // filter output fails, node prefs can still be saved
    for (int boot = 0; boot < 5; ++boot) {
      FilterPrefs p;
      bool saved = false;
      EXPECT_EQ(bootAdvert(fs, p, cap, &saved), initial > 3 ? 3 : initial);
      EXPECT_EQ(saved, boot == 0 && initial > 3);
      EXPECT_EQ(sidecar(fs), v2);
    }
    fs.fail_open = false;
    bool saved = false;
    FilterPrefs retry;
    bootAdvert(fs, retry, cap, &saved);
    EXPECT_FALSE(saved);
    FilterPrefs after;
    after.begin(&fs);
    EXPECT_FALSE(after.floodMaxAdvertPending());
    EXPECT_EQ(after.filter_public, 1);
    EXPECT_EQ(after.advert_hours, 72);
  }
}

TEST(FloodMaxAdvert, PureFunctionIsLowerOnly) {
  EXPECT_EQ(FilterPrefs::migrateFloodMaxAdvert(64), 3);
  EXPECT_EQ(FilterPrefs::migrateFloodMaxAdvert(8), 3);
  EXPECT_EQ(FilterPrefs::migrateFloodMaxAdvert(4), 3);
  EXPECT_EQ(FilterPrefs::migrateFloodMaxAdvert(3), 3);
  EXPECT_EQ(FilterPrefs::migrateFloodMaxAdvert(2), 2);
  EXPECT_EQ(FilterPrefs::migrateFloodMaxAdvert(0), 0);
}

TEST(FloodMaxAdvert, FreshInstallGetsThree) {
  MockFS fs;
  FilterPrefs p;
  uint8_t v = 8;
  EXPECT_EQ(bootAdvert(fs, p, v), 3);
  EXPECT_EQ(sidecar(fs), "{f_1byte:1,f_data:1,f_public:0,f_ver:3,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150,fl_st:10,fl_sm:60,f_led:0}");
}

TEST(FloodMaxAdvert, ExistingV2With8BecomesThree) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:0,f_data:1,f_public:0,f_ver:2}";
  FilterPrefs p;
  uint8_t v = 8;
  EXPECT_EQ(bootAdvert(fs, p, v), 3);
  EXPECT_EQ(p.version, 3);
  EXPECT_EQ(p.filter_1byte, 0);   // v2 step does not run again
  EXPECT_EQ(sidecar(fs), "{f_1byte:0,f_data:1,f_public:0,f_ver:3,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150,fl_st:10,fl_sm:60,f_led:0}");
}

TEST(FloodMaxAdvert, StricterValuesAreKept) {
  for (uint8_t start : {0, 1, 2}) {
    MockFS fs;
    fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_data:1,f_public:0,f_ver:2}";
    FilterPrefs p;
    uint8_t v = start;
    EXPECT_EQ(bootAdvert(fs, p, v), start);
    EXPECT_EQ(p.version, 3);
  }
}

TEST(FloodMaxAdvert, OperatorChoiceSurvivesLaterBoots) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_data:1,f_public:0,f_ver:2}";
  FilterPrefs p;
  uint8_t v = 8;
  ASSERT_EQ(bootAdvert(fs, p, v), 3);
  v = 8;   // operator runs: set flood.max.advert 8
  for (int boot = 0; boot < 3; boot++) {
    FilterPrefs q;
    EXPECT_EQ(bootAdvert(fs, q, v), 8);
  }
}

TEST(FloodMaxAdvert, AlreadyV3IsUntouched) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_data:1,f_public:0,f_ver:3}";
  FilterPrefs p;
  uint8_t v = 40;
  bool saved = false;
  EXPECT_EQ(bootAdvert(fs, p, v, &saved), 40);
  EXPECT_FALSE(saved);
}

TEST(FloodMaxAdvert, OlderVersionsGetBothSteps) {
  for (const char* file : {"{f_1byte:0,f_data:1,f_public:0}", "{f_1byte:0,f_data:1,f_public:0,f_ver:1}"}) {
    MockFS fs;
    fs.files[FILTER_PREFS_FILE] = file;
    FilterPrefs p;
    uint8_t v = 8;
    EXPECT_EQ(bootAdvert(fs, p, v), 3);
    EXPECT_EQ(p.filter_1byte, 1);
    EXPECT_EQ(p.version, 3);
  }
}

TEST(FloodMaxAdvert, FailedNodePrefsSaveRetriesNextBoot) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_data:1,f_public:0,f_ver:2}";
  FilterPrefs p;
  p.begin(&fs);
  uint8_t cap = 12;
  bool attempted = false;
  p.applyFloodMaxAdvert(&fs, cap, [&]() { attempted = true; return false; });
  ASSERT_TRUE(attempted);
  ASSERT_TRUE(p.floodMaxAdvertPending());
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_TRUE(q.floodMaxAdvertPending());
}

TEST(FloodMaxAdvert, RaisedVersionKeepsOperatorValue) {
  // Saved by a build whose FILTER_PREFS_VERSION was already past the step (here 3), operator chose 8.
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_data:1,f_public:0,f_ver:4}";
  FilterPrefs p;
  uint8_t v = 8;
  bool saved = false;
  EXPECT_EQ(bootAdvert(fs, p, v, &saved), 8);
  EXPECT_FALSE(saved);
  EXPECT_EQ(p.version, 4);
  // A file at exactly 3 also keeps 8.
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_data:1,f_public:0,f_ver:3}";
  FilterPrefs q;
  EXPECT_EQ(bootAdvert(fs, q, v), 8);
}

TEST(FloodMaxAdvert, FinishNeverLowersVersion) {
  MockFS fs;
  FilterPrefs p;
  p.begin(&fs);
  p.version = 5;
  ASSERT_TRUE(p.finishFloodMaxAdvert(&fs));
  EXPECT_EQ(p.version, 5);
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.version, 5);
}

TEST(FloodMaxAdvert, StepsUseTheirOwnFixedVersion) {
  // A future step 4 must not make the version 3 step pending again.
  EXPECT_TRUE(FilterPrefs::stepPending(2, FILTER_PREFS_V_FLOOD_MAX_ADVERT));
  EXPECT_FALSE(FilterPrefs::stepPending(3, FILTER_PREFS_V_FLOOD_MAX_ADVERT));
  EXPECT_FALSE(FilterPrefs::stepPending(4, FILTER_PREFS_V_FLOOD_MAX_ADVERT));
  EXPECT_TRUE(FilterPrefs::stepPending(3, FILTER_PREFS_V_STM32WL_RX_GAIN));
  EXPECT_FALSE(FilterPrefs::stepPending(4, FILTER_PREFS_V_STM32WL_RX_GAIN));
}

TEST(STM32WLRxGainMigration, FreshDefaultOnlyWritesTheVersionMarker) {
  MockFS fs;
  FilterPrefs p;
  uint8_t cap = 8;
  uint8_t gain = 1;
  int flood_saves = 0;
  int gain_saves = 0;

  p.begin(&fs);
  p.applyFloodMaxAdvert(&fs, cap, [&]() { flood_saves++; return true; });
  ASSERT_FALSE(p.floodMaxAdvertPending());
  p.applySTM32WLRxGain(&fs, gain, [&]() { gain_saves++; return true; });

  EXPECT_EQ(cap, 3);
  EXPECT_EQ(gain, 1);
  EXPECT_EQ(flood_saves, 1);   // separate version 3 node migration
  EXPECT_EQ(gain_saves, 0);    // fresh rxgain default was already enabled
  EXPECT_EQ(p.version, FILTER_PREFS_V_STM32WL_RX_GAIN);
  EXPECT_NE(sidecar(fs).find("f_ver:4"), std::string::npos);
}

TEST(STM32WLRxGainMigration, UpgradeChangesOldZeroAndPersistsItOnce) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_ver:3,f_public:1}";
  FilterPrefs p;
  uint8_t gain = 0;
  int node_saves = 0;

  p.begin(&fs);
  p.applySTM32WLRxGain(&fs, gain, [&]() { node_saves++; return true; });

  EXPECT_EQ(gain, 1);
  EXPECT_EQ(node_saves, 1);
  EXPECT_EQ(p.version, FILTER_PREFS_V_STM32WL_RX_GAIN);
  EXPECT_FALSE(p.stm32wlRxGainPending());
}

TEST(STM32WLRxGainMigration, UpgradeWithOldOneAvoidsNodePrefsWrite) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_ver:3}";
  FilterPrefs p;
  uint8_t gain = 1;
  int node_saves = 0;

  p.begin(&fs);
  p.applySTM32WLRxGain(&fs, gain, [&]() { node_saves++; return true; });

  EXPECT_EQ(gain, 1);
  EXPECT_EQ(node_saves, 0);
  EXPECT_EQ(p.version, FILTER_PREFS_V_STM32WL_RX_GAIN);
}

TEST(STM32WLRxGainMigration, FailedNodePrefsSaveKeepsStepPending) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_ver:3}";
  FilterPrefs p;
  uint8_t gain = 0;
  int node_saves = 0;

  p.begin(&fs);
  p.applySTM32WLRxGain(&fs, gain, [&]() { node_saves++; return false; });
  EXPECT_EQ(gain, 1);   // active boot keeps legacy hardware behavior
  EXPECT_EQ(node_saves, 1);
  EXPECT_TRUE(p.stm32wlRxGainPending());
  EXPECT_EQ(sidecar(fs), "{f_ver:3}");

  gain = 0;   // failed node save means the next boot reloads the old value
  FilterPrefs retry;
  retry.begin(&fs);
  EXPECT_TRUE(retry.stm32wlRxGainPending());
  retry.applySTM32WLRxGain(&fs, gain, [&]() { node_saves++; return true; });
  EXPECT_EQ(gain, 1);
  EXPECT_EQ(node_saves, 2);
  EXPECT_FALSE(retry.stm32wlRxGainPending());
}

TEST(STM32WLRxGainMigration, FailedMarkerRetriesWithoutRewritingNodePrefs) {
  MockFS fs;
  const std::string v3 = "{f_ver:3,f_public:1}";
  fs.files[FILTER_PREFS_FILE] = v3;
  fs.fail_open = true;
  uint8_t gain = 0;
  int node_saves = 0;

  for (int boot = 0; boot < 4; boot++) {
    FilterPrefs p;
    p.begin(&fs);
    p.applySTM32WLRxGain(&fs, gain, [&]() { node_saves++; return true; });
    EXPECT_EQ(gain, 1);
    EXPECT_EQ(node_saves, 1);
    EXPECT_EQ(sidecar(fs), v3);
  }

  fs.fail_open = false;
  FilterPrefs retry;
  retry.begin(&fs);
  retry.applySTM32WLRxGain(&fs, gain, [&]() { node_saves++; return true; });
  EXPECT_EQ(node_saves, 1);

  FilterPrefs after;
  after.begin(&fs);
  EXPECT_FALSE(after.stm32wlRxGainPending());
  EXPECT_EQ(after.version, FILTER_PREFS_V_STM32WL_RX_GAIN);
  EXPECT_EQ(after.filter_public, 1);
}

TEST(STM32WLRxGainMigration, ExplicitOffPersistsAfterMarker) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_ver:3}";
  uint8_t gain = 1;
  FilterPrefs first;
  first.begin(&fs);
  first.applySTM32WLRxGain(&fs, gain, []() { return true; });
  ASSERT_FALSE(first.stm32wlRxGainPending());

  gain = 0;   // operator persisted: set radio.rxgain off
  int node_saves = 0;
  for (int boot = 0; boot < 3; boot++) {
    FilterPrefs p;
    p.begin(&fs);
    p.applySTM32WLRxGain(&fs, gain, [&]() { node_saves++; return true; });
    EXPECT_EQ(gain, 0);
  }
  EXPECT_EQ(node_saves, 0);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

TEST(AdvertBloom, MigrationAndPersistence) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_data:1,f_public:1,f_ver:3}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.advert_hours, 40);
  p.advert_hours = 24;
  ASSERT_TRUE(p.save(&fs));
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.advert_hours, 24);
  EXPECT_EQ(q.filter_public, 1);
  EXPECT_FALSE(q.floodMaxAdvertPending());
}

TEST(AdvertBloom, Limits) {
  uint16_t h;
  for (auto s : {"1","22","255","-1","on","24h","65536","24 1","00 1",""})
    EXPECT_FALSE(savemesh::AdvertBloom::parseHours(s, &h)) << s;
  for (auto s : {"23","24","40","254","48 "})
    EXPECT_TRUE(savemesh::AdvertBloom::parseHours(s, &h));
  for (auto s : {"0","off","OFF","Off ","0 "}) {
    h = 99;
    EXPECT_TRUE(savemesh::AdvertBloom::parseHours(s, &h)) << s;
    EXPECT_EQ(h, 0);
  }
}

TEST(AdvertBloom, OffPersistsAndSanitiseKeepsIt) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:1,f_data:1,f_public:0,f_ver:3,f_adv:0}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.advert_hours, 0);
  p.advert_hours = 0;
  ASSERT_TRUE(p.save(&fs));
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.advert_hours, 0);
  for (const char* bad : {"{f_ver:3,f_adv:1}", "{f_ver:3,f_adv:22}", "{f_ver:3,f_adv:255}"}) {
    MockFS g;
    g.files[FILTER_PREFS_FILE] = bad;
    FilterPrefs r;
    r.begin(&g);
    EXPECT_EQ(r.advert_hours, 40) << bad;
  }
  MockFS keep;
  keep.files[FILTER_PREFS_FILE] = "{f_ver:3,f_adv:23}";
  FilterPrefs k;
  k.begin(&keep);
  EXPECT_EQ(k.advert_hours, 23);
  MockFS fresh;
  FilterPrefs d;
  d.begin(&fresh);
  EXPECT_EQ(d.advert_hours, 40);
}

TEST(AdvertBloom, UnallocatedAdmitsEverythingAndTickIsNoOp) {
  const uint32_t H = 3600000;
  uint8_t a[32]{}, local[32]{};
  savemesh::AdvertBloom f;
  EXPECT_FALSE(f.active());
  EXPECT_FALSE(f.allocationFailed());
  EXPECT_TRUE(f.admit(a, local, 40, 0));
  EXPECT_TRUE(f.admit(a, local, 40, 1));
  f.tick(100 * H);
  EXPECT_FALSE(f.active());
  EXPECT_TRUE(f.admit(a, local, 40, 100 * H));
}

TEST(AdvertBloom, AllocateReleaseLifecycle) {
  uint8_t a[32]{}, local[32]{};
  savemesh::AdvertBloom f;
  ASSERT_TRUE(f.allocate());
  EXPECT_TRUE(f.active());
  EXPECT_FALSE(f.allocationFailed());
  ASSERT_TRUE(f.allocate());   // idempotent, keeps history
  EXPECT_TRUE(f.admit(a, local, 40, 10));
  EXPECT_FALSE(f.admit(a, local, 40, 11));
  f.release();
  EXPECT_FALSE(f.active());
  EXPECT_FALSE(f.allocationFailed());
  EXPECT_TRUE(f.admit(a, local, 40, 12));
  f.release();   // safe twice
  ASSERT_TRUE(f.allocate());
  EXPECT_TRUE(f.admit(a, local, 40, 13));   // history is empty again
}

TEST(AdvertBloom, AllocationFailureStateClearsOnRelease) {
  savemesh::AdvertBloom f;
  f.simulateAllocationFailure();
  EXPECT_FALSE(f.active());
  EXPECT_TRUE(f.allocationFailed());

  f.release();   // intentional filter advert off
  EXPECT_FALSE(f.active());
  EXPECT_FALSE(f.allocationFailed());

  ASSERT_TRUE(f.allocate());
  EXPECT_TRUE(f.active());
  EXPECT_FALSE(f.allocationFailed());
}

TEST(AdvertBloom, SettingWhileUnallocatedIsPending) {
  // Mirrors MyMesh: a non-zero saved value needs the table, or it takes effect after reboot.
  savemesh::AdvertBloom f;
  uint8_t hours = 40;
  EXPECT_TRUE(hours != 0 && !f.active());   // pending reboot
  EXPECT_FALSE(f.allocationFailed());
  ASSERT_TRUE(f.allocate());
  EXPECT_FALSE(hours != 0 && !f.active());
  f.release();
  hours = 0;
  EXPECT_FALSE(hours != 0 && !f.active());   // off, nothing pending
}

TEST(AdvertBloom, BoundariesAndIdentity) {
  const uint32_t H = 3600000;
  uint8_t a[32]{}, b[32]{}, local[32]{};
  b[31] = 1;
  for (unsigned h : {24u,40u,254u}) {
    savemesh::AdvertBloom f;
    ASSERT_TRUE(f.allocate(0));
    ASSERT_TRUE(f.admit(a, local, h, H-1));
    EXPECT_FALSE(f.admit(a, local, h, H));
    EXPECT_TRUE(f.admit(b, local, h, H));
    EXPECT_FALSE(f.admit(a, local, h, (h+1)*H-2));
    EXPECT_TRUE(f.admit(a, local, h, (h+1)*H));
  }
}

TEST(AdvertBloom, RolloverAndLiveSetting) {
  const uint32_t H = 3600000;
  const uint32_t start = UINT32_MAX - H;
  uint8_t a[32]{}, local[32]{};
  savemesh::AdvertBloom f;
  ASSERT_TRUE(f.allocate(start));
  EXPECT_TRUE(f.admit(a, local, 40, start));
  EXPECT_FALSE(f.admit(a, local, 24, start + 23*H));
  EXPECT_FALSE(f.admit(a, local, 40, start + 25*H));
  EXPECT_TRUE(f.admit(a, local, 24, start + 25*H));
}

namespace {
struct Request {
  bool flood = true;
  uint8_t type = 0, payload_len = 33, payload[33] = {0x42, 0xA7};
  bool isRouteFlood() const { return flood; }
  uint8_t getPayloadType() const { return type; }
};
using savemesh::FlowSettings;
using savemesh::RequestFlow;
}

TEST(RequestFlow, RateAndRollover) {
  RequestFlow f;
  FlowSettings c;
  Request p;
  uint32_t t = UINT32_MAX - 10000;
  for (int i=0; i<3; ++i) EXPECT_TRUE(f.allow(&p,c,t));
  EXPECT_FALSE(f.allow(&p,c,t+1));
  EXPECT_FALSE(f.allow(&p,c,t+59999));
  EXPECT_TRUE(f.allow(&p,c,t+60000));
  p.type = 7;
  for (int i=0; i<4; ++i) EXPECT_TRUE(f.allow(&p,c,t+60000));
  EXPECT_FALSE(f.allow(&p,c,t+209999));
  EXPECT_TRUE(f.allow(&p,c,t+210000));
}

TEST(RequestFlow, BypassAndIdentity) {
  RequestFlow f;
  FlowSettings c;
  c.reqBurst = c.anonBurst = 1;
  Request p;
  EXPECT_TRUE(f.allow(&p,c,0));
  EXPECT_FALSE(f.allow(&p,c,0));
  p.flood = false;
  EXPECT_TRUE(f.allow(&p,c,0));
  p.flood = true;
  p.payload[0]++;
  EXPECT_TRUE(f.allow(&p,c,0));
  p.payload[1]++;
  EXPECT_TRUE(f.allow(&p,c,0));
  for (unsigned type=1; type<16; type++) {
    if (type==7) continue;
    p.type=type;
    for (int i=0;i<8;i++) EXPECT_TRUE(f.allow(&p,c,0));
  }
  p.type=7;
  EXPECT_TRUE(f.allow(&p,c,0));
  p.payload[7]++;
  EXPECT_FALSE(f.allow(&p,c,0));
  p.payload[6]++;
  EXPECT_TRUE(f.allow(&p,c,0));
  p.flood=false;
  EXPECT_TRUE(f.allow(&p,c,0));
  p.flood=true;
  p.payload_len=6;
  EXPECT_FALSE(f.allow(&p,c,900000));
  c.anonBurst=0;
  EXPECT_TRUE(f.allow(&p,c,900000));
}

TEST(RequestFlow, RegularPollingAndManualMode) {
  for (bool autoMode : {false,true}) for (int type : {0,7}) {
    RequestFlow f;
    FlowSettings c;
    c.automatic=autoMode;
    Request p;
    p.type=type;
    unsigned allowed=0;
    for(unsigned i=0;i<100;i++) {
      bool ok=f.allow(&p,c,i*(type ? 150000U : 60000U));
      if(i>=80 && ok) allowed++;
    }
    EXPECT_EQ(allowed,autoMode ? 10u : 20u);
  }
}

TEST(RequestFlow, Configuration) {
  MockFS fs;
  FilterPrefs prefs;
  fs.files[FILTER_PREFS_FILE]="{f_ver:3,f_public:1,f_adv:72}";
  prefs.begin(&fs);
  EXPECT_EQ(prefs.flow.reqBurst,3);
  EXPECT_EQ(prefs.flow.anonSeconds,150);
  RequestFlow f;
  char out[96];
  auto cmd=[&](const char* text) { return prefs.flowCommand(&fs,f,text,out); };
  EXPECT_FALSE(cmd("filter public off"));
  EXPECT_FALSE(cmd("filter autoflowx"));
  EXPECT_TRUE(cmd("filter flow"));
  EXPECT_STREQ(out,"> flow on, autoflow on, req 3/60, anon 4/150, sweep 10/60m");
  for(auto s : {"filter flow req 256 60","filter flow anon 1 0","filter flow req -1 60",
                "filter flow req 1 3601","filter flow req 3 2x","filter autoflow 1"}) {
    ASSERT_TRUE(cmd(s));
    EXPECT_EQ(strncmp(out,"Error",5),0);
  }
  ASSERT_TRUE(cmd("filter autoflow off"));
  ASSERT_TRUE(cmd("filter flow req 255 3600"));
  ASSERT_TRUE(cmd("filter flow anon 0 1"));
  ASSERT_TRUE(cmd("filter flow off"));
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.filter_public,1);
  EXPECT_EQ(q.advert_hours,72);
  EXPECT_EQ(q.flow.enabled,0);
  EXPECT_EQ(q.flow.automatic,0);
  EXPECT_EQ(q.flow.reqSeconds,3600);
  EXPECT_EQ(q.flow.reqBurst,255);
  EXPECT_EQ(q.flow.anonBurst,0);
  EXPECT_TRUE(cmd("filter autoflow on"));
  EXPECT_EQ(prefs.flow.enabled,0);
  fs.fail_writes=true;
  EXPECT_TRUE(cmd("filter flow on"));
  EXPECT_EQ(prefs.flow.enabled,0);
  EXPECT_EQ(strncmp(out,"Error",5),0);
}

TEST(RequestFlow, Capacity) {
  RequestFlow f;
  FlowSettings c;
  c.reqBurst=1;
  Request p;
  EXPECT_EQ(sizeof(f),24u*RequestFlow::Slots+28u*RequestFlow::SweepSlots);
  auto id=[&](unsigned i) { p.payload[0]=i&255; p.payload[1]=i>>8; };
  for(unsigned i=0;i<=RequestFlow::Slots;i++) {
    id(i);
    EXPECT_TRUE(f.allow(&p,c,i));
  }
  id(1);
  EXPECT_FALSE(f.allow(&p,c,500));
  id(0);
  EXPECT_TRUE(f.allow(&p,c,501));
}

TEST(RequestFlow, EvictionKeepsThrottledFlows) {
  RequestFlow f;
  FlowSettings c;
  c.reqBurst=1;
  Request p;
  auto id=[&](unsigned i) { p.payload[0]=i&255; p.payload[1]=i>>8; };
  // Flow 0 is the oldest and throttled. The rest were seen later but their
  // burst is spent (due in the past after waiting), so they carry no debt.
  id(0);
  EXPECT_TRUE(f.allow(&p,c,0));
  for(unsigned i=1;i<RequestFlow::Slots;i++) {
    c.reqSeconds=1;
    id(i);
    EXPECT_TRUE(f.allow(&p,c,i));
  }
  c.reqSeconds=60;
  const uint32_t t=10000; // flows 1.. are no longer ahead, flow 0 still is
  // Only Slots-1 debt-free rows can be displaced before the all-busy rule applies.
  for(unsigned i=0;i<RequestFlow::Slots-1;i++) {
    id(RequestFlow::Slots+i);
    EXPECT_TRUE(f.allow(&p,c,t+i));
  }
  id(0);
  EXPECT_FALSE(f.allow(&p,c,t+RequestFlow::Slots)); // survived, still throttled
}

TEST(RequestFlow, EvictionFallsBackToOldestWhenAllThrottled) {
  RequestFlow f;
  FlowSettings c;
  c.reqBurst=1;
  Request p;
  auto id=[&](unsigned i) { p.payload[0]=i&255; p.payload[1]=i>>8; };
  for(unsigned i=0;i<RequestFlow::Slots;i++) { id(i); EXPECT_TRUE(f.allow(&p,c,i)); }
  id(RequestFlow::Slots);
  EXPECT_TRUE(f.allow(&p,c,RequestFlow::Slots));
  id(0);                                   // oldest was evicted
  EXPECT_TRUE(f.allow(&p,c,RequestFlow::Slots+1));
}

namespace {
// ANON_REQ to destination d from claimed key k.
struct Login : Request {
  Login(uint8_t d, uint8_t k) { type=7; payload[0]=d; for(int i=1;i<=6;i++) payload[i]=k; payload[7]=k; }
};
}

TEST(LoginSweep, CapsDistinctDestinations) {
  RequestFlow f;
  FlowSettings c;
  c.anonBurst=255;
  for(unsigned d=1;d<=10;d++) { Login p(d,1); EXPECT_TRUE(f.allow(&p,c,d)); }
  Login eleventh(11,1);
  EXPECT_FALSE(f.allow(&eleventh,c,20));
  Login again(3,1);
  EXPECT_TRUE(f.allow(&again,c,21));
  Login other(11,2);                      // other keys are unaffected
  EXPECT_TRUE(f.allow(&other,c,22));
  EXPECT_FALSE(f.allow(&eleventh,c,23));
}

TEST(LoginSweep, WindowExpiryAndWrap) {
  RequestFlow f;
  FlowSettings c;
  c.anonBurst=255;
  c.sweepTargets=2;
  c.sweepMinutes=1;
  const uint32_t t=UINT32_MAX-30000;
  Login a(1,1),b(2,1),d(3,1);
  EXPECT_TRUE(f.allow(&a,c,t));
  EXPECT_TRUE(f.allow(&b,c,t+1));
  EXPECT_FALSE(f.allow(&d,c,t+59999));    // spans the 32-bit wrap
  EXPECT_TRUE(f.allow(&d,c,t+60000));     // new window
  EXPECT_TRUE(f.allow(&a,c,t+60001));     // second target of the new window
  EXPECT_FALSE(f.allow(&b,c,t+60002));    // third rejected
}

TEST(LoginSweep, OffAndOtherTypesBypass) {
  RequestFlow f;
  FlowSettings c;
  c.anonBurst=255;
  c.sweepTargets=0;
  for(unsigned d=1;d<=40;d++) { Login p(d,1); EXPECT_TRUE(f.allow(&p,c,d)); }
  c.sweepTargets=1;
  Login a(1,9),b(2,9);
  EXPECT_TRUE(f.allow(&a,c,100));
  b.flood=false;
  EXPECT_TRUE(f.allow(&b,c,100));         // direct is never evaluated
  b.flood=true;
  b.type=0;                               // REQ is not swept
  EXPECT_TRUE(f.allow(&b,c,100));
}

TEST(LoginSweep, RejectedSweepSpendsNoBudgetAndRejectedGcraRecordsNothing) {
  RequestFlow f;
  FlowSettings c;
  c.anonBurst=1;
  c.sweepTargets=1;
  Login a(1,1),b(2,1);
  EXPECT_TRUE(f.allow(&a,c,0));
  EXPECT_FALSE(f.allow(&b,c,0));          // sweep reject
  c.sweepTargets=2;
  EXPECT_TRUE(f.allow(&b,c,0));           // flow (2,1) budget was untouched
  // GCRA reject must not add a destination.
  RequestFlow g;
  c.sweepTargets=2;
  Login x(1,5),y(2,5);
  EXPECT_TRUE(g.allow(&x,c,0));
  EXPECT_FALSE(g.allow(&x,c,1));          // GCRA reject, same destination
  Login z(3,5);
  EXPECT_TRUE(g.allow(&y,c,2));
  EXPECT_FALSE(g.allow(&z,c,3));          // two used, third rejected
  RequestFlow h;
  c.anonBurst=1;
  c.sweepTargets=2;
  EXPECT_TRUE(h.allow(&x,c,0));
  EXPECT_FALSE(h.allow(&x,c,1));
  EXPECT_TRUE(h.allow(&y,c,1));
  EXPECT_FALSE(h.allow(&z,c,2));
}

TEST(LoginSweep, TableFullEvictsOldestWindow) {
  RequestFlow f;
  FlowSettings c;
  c.anonBurst=255;
  c.sweepTargets=1;
  for(unsigned k=0;k<RequestFlow::SweepSlots;k++) { Login p(1,k+1); EXPECT_TRUE(f.allow(&p,c,k)); }
  Login fresh(1,200);
  EXPECT_TRUE(f.allow(&fresh,c,1000));    // evicts key 1
  Login second(2,2);
  EXPECT_FALSE(f.allow(&second,c,1001));  // key 2 still tracked
  Login evicted(2,1);
  EXPECT_TRUE(f.allow(&evicted,c,1002));  // key 1 forgotten
}

TEST(LoginSweep, CliLimitsAndPersistence) {
  MockFS fs;
  FilterPrefs prefs;
  fs.files[FILTER_PREFS_FILE]="{f_ver:3}";
  prefs.begin(&fs);
  EXPECT_EQ(prefs.flow.sweepTargets,10);  // missing keys read as defaults
  EXPECT_EQ(prefs.flow.sweepMinutes,60);
  RequestFlow f;
  char out[160];
  auto cmd=[&](const char* t) { EXPECT_TRUE(prefs.flowCommand(&fs,f,t,out)); };
  cmd("filter flow sweep");
  EXPECT_STREQ(out,"> sweep 10/60m");
  for(auto s : {"filter flow sweep 17 60","filter flow sweep 5 0","filter flow sweep 5 1441",
                "filter flow sweep 5","filter flow sweep x","filter flow sweep -1 5","filter flow sweep 5 5x"}) {
    cmd(s);
    EXPECT_EQ(strncmp(out,"Error",5),0) << s;
  }
  EXPECT_EQ(prefs.flow.sweepTargets,10);
  cmd("filter flow sweep 16 1440"); EXPECT_STREQ(out,"OK");
  cmd("filter flow sweep 0 1");     EXPECT_STREQ(out,"OK");
  cmd("filter flow sweep 3 7");     EXPECT_STREQ(out,"OK");
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.flow.sweepTargets,3);
  EXPECT_EQ(q.flow.sweepMinutes,7);
  cmd("filter flow");
  EXPECT_STREQ(out,"> flow on, autoflow on, req 3/60, anon 4/150, sweep 3/7m");
  cmd("filter flow sweep off");
  cmd("filter flow sweep");
  EXPECT_STREQ(out,"> sweep off");
  FilterPrefs r;
  r.begin(&fs);
  EXPECT_EQ(r.flow.sweepTargets,0);
  EXPECT_EQ(r.flow.sweepMinutes,7);
  fs.fail_writes=true;
  cmd("filter flow sweep 5 5");
  EXPECT_EQ(strncmp(out,"Error",5),0);
  EXPECT_EQ(prefs.flow.sweepTargets,0);   // rolled back
  fs.fail_writes=false;
  fs.files[FILTER_PREFS_FILE]="{f_ver:3,fl_st:99,fl_sm:0}";
  FilterPrefs bad;
  bad.begin(&fs);
  EXPECT_EQ(bad.flow.sweepTargets,10);
  EXPECT_EQ(bad.flow.sweepMinutes,60);
}

// Transactional save: a failed or interrupted save must never lose the
// previous settings on disk.

static const char* kTmp = FILTER_PREFS_TMP;

static const char* kUserFile =
    "{f_1byte:1,f_data:1,f_public:1,f_ver:3,f_adv:72,fl_on:0,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150,fl_st:10,fl_sm:60,f_led:0}";

static void expectUserConfig(MockFS& fs) {
  FilterPrefs q;
  q.begin(&fs);   // simulated reboot
  EXPECT_EQ(q.filter_public, 1);
  EXPECT_EQ(q.flow.enabled, 0);
  EXPECT_EQ(q.advert_hours, 72);
  EXPECT_EQ(q.version, 3);
  EXPECT_FALSE(q.floodMaxAdvertPending());
}

TEST(TransactionalSave, FailedWriteDuringFlowCommandKeepsConfigAfterReboot) {
  // filter public on, filter flow off, filter advert 72, each saved.
  MockFS fs;
  FilterPrefs prefs;
  uint8_t flood_max_advert = 8;
  bootAdvert(fs, prefs, flood_max_advert);
  savemesh::RequestFlow table;
  char out[96];
  prefs.filter_public = 1;
  ASSERT_TRUE(prefs.save(&fs));
  ASSERT_TRUE(prefs.flowCommand(&fs, table, "filter flow off", out));
  ASSERT_STREQ(out, "OK");
  prefs.advert_hours = 72;
  ASSERT_TRUE(prefs.save(&fs));
  ASSERT_EQ(fs.files[FILTER_PREFS_FILE], kUserFile);
  fs.fail_writes = true;
  ASSERT_TRUE(prefs.flowCommand(&fs, table, "filter flow on", out));
  EXPECT_STREQ(out, "Error - could not save filter settings");
  EXPECT_EQ(prefs.flow.enabled, 0);
  fs.fail_writes = false;
  EXPECT_EQ(fs.files[FILTER_PREFS_FILE], kUserFile);
  EXPECT_FALSE(fs.exists(kTmp));
  expectUserConfig(fs);
}

TEST(TransactionalSave, PartialWriteAndOpenFailureKeepOldFile) {
  for (int mode = 0; mode < 2; mode++) {
    MockFS fs;
    fs.files[FILTER_PREFS_FILE] = kUserFile;
    FilterPrefs p;
    p.begin(&fs);
    p.flow.enabled = 1;
    if (mode == 0) fs.write_budget = 20;
    if (mode == 1) fs.fail_open = true;
    EXPECT_FALSE(p.save(&fs)) << mode;
    fs.write_budget = -1;
    fs.fail_open = false;
    EXPECT_EQ(fs.files[FILTER_PREFS_FILE], kUserFile) << mode;
    EXPECT_FALSE(fs.exists(kTmp)) << mode;
    expectUserConfig(fs);
  }
}

TEST(TransactionalSave, FailedRenameRejectsTheChangeAcrossReboot) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = kUserFile;
  FilterPrefs p;
  p.begin(&fs);
  savemesh::RequestFlow table;
  char out[160];
  fs.fail_rename = true;
  ASSERT_TRUE(p.flowCommand(&fs, table, "filter flow on", out));
  EXPECT_STREQ(out, "Error - could not save filter settings");
  EXPECT_EQ(p.flow.enabled, 0);
  fs.fail_rename = false;
  EXPECT_EQ(fs.files.at(FILTER_PREFS_FILE), kUserFile);
  EXPECT_FALSE(fs.exists(kTmp));
  expectUserConfig(fs);
}

TEST(TransactionalSave, TwoConsecutiveFailuresKeepTheLastCommit) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = kUserFile;
  FilterPrefs p;
  p.begin(&fs);
  p.filter_public = 0;
  fs.fail_rename = true;
  ASSERT_FALSE(p.save(&fs));
  fs.fail_rename = false;
  fs.fail_open = true;
  EXPECT_FALSE(p.save(&fs));
  fs.fail_open = false;
  expectUserConfig(fs);
}

TEST(TransactionalSave, SuccessfulSaveLeavesNoTmp) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = kUserFile;
  FilterPrefs p;
  p.begin(&fs);
  p.flow.enabled = 1;
  ASSERT_TRUE(p.save(&fs));
  EXPECT_FALSE(fs.exists(kTmp));
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.flow.enabled, 1);
  EXPECT_EQ(q.advert_hours, 72);
}

TEST(TransactionalSave, RenameThatCannotOverwriteUsesBackup) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = kUserFile;
  fs.rename_fails_on_existing = true;
  FilterPrefs p;
  p.begin(&fs);
  p.flow.enabled = 1;
  ASSERT_TRUE(p.save(&fs));
  EXPECT_FALSE(fs.exists(kTmp));
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.flow.enabled, 1);
  EXPECT_EQ(q.filter_public, 1);
}

TEST(TransactionalSave, PowerLossBeforeOrAfterCommit) {
  for (bool committed : {false, true}) {
    MockFS fs;
    fs.files[FILTER_PREFS_FILE] = kUserFile;
    fs.rename_fails_on_existing = true;
    fs.crash_after_rename_to = committed ? FILTER_PREFS_FILE : FILTER_PREFS_BACKUP;
    FilterPrefs p;
    p.begin(&fs);
    p.flow.enabled = 1;
    p.advert_hours = 48;
    p.save(&fs);
    ASSERT_TRUE(fs.dead);
    fs.dead = false;
    fs.crash_after_rename_to.clear();
    FilterPrefs q;
    q.begin(&fs);
    EXPECT_EQ(q.flow.enabled, committed ? 1 : 0);
    EXPECT_EQ(q.advert_hours, committed ? 48 : 72);
    EXPECT_EQ(q.filter_public, 1);
    EXPECT_FALSE(q.floodMaxAdvertPending());
    EXPECT_TRUE(fs.exists(FILTER_PREFS_FILE));
    EXPECT_FALSE(fs.exists(FILTER_PREFS_BACKUP));
    EXPECT_FALSE(fs.exists(kTmp));
  }
}

TEST(TransactionalSave, FailedPromotionCannotLoseTheOnlyCopy) {
  for (auto path : {FILTER_PREFS_BACKUP, FILTER_PREFS_TMP}) {
    MockFS fs;
    fs.files[path] = kUserFile;
    fs.fail_rename = true;
    FilterPrefs p;
    p.begin(&fs);
    EXPECT_TRUE(p.readFailed);
    EXPECT_EQ(p.advert_hours, 72);
    fs.fail_rename = false;
    p.advert_hours = 40;
    EXPECT_FALSE(p.save(&fs));
    EXPECT_EQ(fs.files.at(path), kUserFile);
    expectUserConfig(fs);
  }
}

TEST(TransactionalSave, OpenErrorsDeferRecoveryAndMigration) {
  for (auto path : {FILTER_PREFS_FILE, FILTER_PREFS_BACKUP, FILTER_PREFS_TMP, "/prefs.json"}) {
    MockFS fs;
    fs.files[path] = kUserFile;
    fs.fail_read_path = path;
    const auto previous = fs.files;
    FilterPrefs p;
    uint8_t cap = 12;
    bool saved = false;
    EXPECT_EQ(bootAdvert(fs, p, cap, &saved), 12);
    EXPECT_FALSE(saved);
    EXPECT_TRUE(p.readFailed);
    EXPECT_FALSE(p.save(&fs));
    EXPECT_EQ(fs.files, previous);
  }
}

TEST(TransactionalSave, MalformedCommittedBackupDoesNotBlockFutureSaves) {
  MockFS fs;
  fs.files[FILTER_PREFS_BACKUP] = "{f_public:1,f_ver:";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_FALSE(fs.exists(FILTER_PREFS_BACKUP));
  EXPECT_EQ(p.filter_public, 0);
  EXPECT_TRUE(p.save(&fs));
}

TEST(FloodMaxAdvert, CorruptMainDoesNotTriggerBootWrites) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_public:1,f_ver:";
  const auto previous = fs.files;
  uint8_t cap = 12;
  for (int i=0; i<10; ++i) {
    FilterPrefs p;
    bool saved = false;
    EXPECT_EQ(bootAdvert(fs, p, cap, &saved), 12);
    EXPECT_FALSE(saved);
    EXPECT_TRUE(p.readFailed);
    EXPECT_EQ(fs.files, previous);
  }
}

TEST(TransactionalSave, RecoversWhenMainIsEmptyOrCorrupt) {
  for (const char* damaged : {"", "{f_1byte:1,f_da"}) {
    MockFS fs;
    fs.files[FILTER_PREFS_FILE] = damaged;
    fs.files[kTmp] = kUserFile;
    FilterPrefs q;
    q.begin(&fs);
    EXPECT_EQ(q.filter_public, 1);
    EXPECT_EQ(q.advert_hours, 72);
    EXPECT_EQ(fs.files[FILTER_PREFS_FILE], kUserFile);
    EXPECT_FALSE(fs.exists(kTmp));
  }
}

TEST(TransactionalSave, StaleTmpWithValidMainIsIgnoredAndRemoved) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = kUserFile;
  fs.files[kTmp] = "{f_1byte:0,f_data:0,f_public:0,f_ver:3,f_adv:24}";
  expectUserConfig(fs);
  EXPECT_FALSE(fs.exists(kTmp));
  EXPECT_EQ(fs.files[FILTER_PREFS_FILE], kUserFile);
}

TEST(TransactionalSave, CorruptTmpWithValidMainKeepsMain) {
  for (const char* bad : {"", "{f_1byte:0,f_da", "garbage"}) {
    MockFS fs;
    fs.files[FILTER_PREFS_FILE] = kUserFile;
    fs.files[kTmp] = bad;
    expectUserConfig(fs);
    EXPECT_FALSE(fs.exists(kTmp));
    EXPECT_EQ(fs.files[FILTER_PREFS_FILE], kUserFile);
  }
}

TEST(TransactionalSave, ValidTmpDeviceIsNeverFresh) {
  MockFS fs;
  fs.files[kTmp] = kUserFile;   // main never written or lost
  expectUserConfig(fs);
}

// A leftover or damaged backup must never block saves. readFailed describes
// the main file only.

static const char* kBadBackups[] = {"", "{f_1byte:0,f_da", "garbage", "{{{{{{{{{{{{{{{{{{{{"};

TEST(ReadFailed, MalformedBackupAloneNeverBlocksSaves) {
  for (const char* bad : kBadBackups) {
    MockFS fs;
    fs.files[kTmp] = bad;   // no main file at all
    FilterPrefs p;
    p.begin(&fs);
    EXPECT_FALSE(p.readFailed) << bad;
    EXPECT_FALSE(fs.exists(kTmp)) << bad;
    EXPECT_TRUE(fs.exists(FILTER_PREFS_FILE)) << bad;
    p.filter_public = 1;
    EXPECT_TRUE(p.save(&fs)) << bad;
    FilterPrefs q;
    q.begin(&fs);
    EXPECT_EQ(q.filter_public, 1) << bad;
    EXPECT_FALSE(q.readFailed) << bad;
  }
}

TEST(ReadFailed, MalformedBackupWithValidMainNeverBlocksSaves) {
  for (const char* bad : kBadBackups) {
    MockFS fs;
    fs.files[FILTER_PREFS_FILE] = kUserFile;
    fs.files[kTmp] = bad;
    FilterPrefs p;
    p.begin(&fs);
    EXPECT_FALSE(p.readFailed) << bad;
    EXPECT_EQ(p.advert_hours, 72) << bad;
    p.filter_data = 0;
    EXPECT_TRUE(p.save(&fs)) << bad;
    FilterPrefs q;
    q.begin(&fs);
    EXPECT_EQ(q.filter_data, 0) << bad;
    EXPECT_EQ(q.advert_hours, 72) << bad;
  }
}

TEST(ReadFailed, StaleBackupLeftBehindDoesNotBlockSave) {
  MockFS fs;
  FilterPrefs p;
  p.begin(&fs);
  fs.files[kTmp] = "{f_1byte:0,f_da";   // appears after boot
  p.filter_public = 1;
  EXPECT_TRUE(p.save(&fs));
  EXPECT_FALSE(fs.exists(kTmp));
}

TEST(ReadFailed, FreshInstallWithNoFilesIsNotAnError) {
  MockFS fs;
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_FALSE(p.readFailed);
  EXPECT_TRUE(fs.exists(FILTER_PREFS_FILE));
  p.filter_led = 1;
  EXPECT_TRUE(p.save(&fs));
  EXPECT_FALSE(p.readFailed);
}

TEST(ReadFailed, EmptyMainFileHoldsNothingToLose) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_FALSE(p.readFailed);
  EXPECT_NE(fs.files[FILTER_PREFS_FILE], "");
}

TEST(ReadFailed, UnreadableMainWithoutBackupIsKeptUntilTheOperatorSaves) {
  for (const char* damaged : {"garbage", "{f_1byte:0,f_data:0,f_public:1,f_ver:3,f_ad"}) {
    MockFS fs;
    fs.files[FILTER_PREFS_FILE] = damaged;
    FilterPrefs p;
    p.begin(&fs);
    EXPECT_TRUE(p.readFailed) << damaged;
    EXPECT_EQ(fs.files[FILTER_PREFS_FILE], damaged) << "begin must not overwrite it";
    // A partial parse leaves no trace in the live values.
    EXPECT_EQ(p.filter_1byte, 1);
    EXPECT_EQ(p.filter_data, 1);
    EXPECT_EQ(p.filter_public, 0);

    // The one-time cap must not run while the filter version is unknown.
    EXPECT_FALSE(p.floodMaxAdvertPending());
    EXPECT_FALSE(p.finishFloodMaxAdvert(&fs));
    EXPECT_EQ(fs.files[FILTER_PREFS_FILE], damaged);

    // An operator change is an explicit save: it replaces the file.
    p.filter_public = 1;
    EXPECT_TRUE(p.save(&fs));
    EXPECT_FALSE(p.readFailed);
    FilterPrefs q;
    q.begin(&fs);
    EXPECT_FALSE(q.readFailed);
    EXPECT_EQ(q.filter_public, 1);
  }
}

TEST(ReadFailed, UnreadableMainWithMalformedBackupIsStillFlagged) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "garbage";
  fs.files[kTmp] = "{f_1byte:0,f_da";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_TRUE(p.readFailed);
  EXPECT_FALSE(fs.exists(kTmp));
  EXPECT_EQ(fs.files[FILTER_PREFS_FILE], "garbage");
}

TEST(ReadFailed, ValidBackupRecoversAndClearsTheFlag) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "garbage";
  fs.files[kTmp] = kUserFile;
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_FALSE(p.readFailed);
  EXPECT_EQ(p.filter_public, 1);
  EXPECT_EQ(fs.files[FILTER_PREFS_FILE], kUserFile);
}

TEST(ReadFailed, PartialMainParseDoesNotLeakIntoBackupRecovery) {
  MockFS fs;
  // Parses f_public:1 and f_adv:99 before it breaks off.
  fs.files[FILTER_PREFS_FILE] = "{f_public:1,f_adv:99,f_ver:3,fl_rb:9,f_le";
  fs.files[kTmp] = "{f_1byte:1,f_data:1,f_ver:3}";   // short backup: other keys keep defaults
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_FALSE(p.readFailed);
  EXPECT_EQ(p.filter_public, 0);
  EXPECT_EQ(p.advert_hours, savemesh::AdvertBloom::DefaultHours);
  EXPECT_EQ(p.flow.reqBurst, 3);
}

TEST(ReadFailed, LegacyPrefsImportBothFilterKeys) {
  MockFS fs;
  fs.files["/prefs.json"] = "{name:\"x\",repeat:{f_data:0,f_1byte:0}}";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_FALSE(p.readFailed);
  EXPECT_EQ(p.filter_data, 0);   // imported
  EXPECT_EQ(p.filter_1byte, 1);  // imported, then forced on once by the version 2 step
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.filter_data, 0);
}

TEST(ReadFailed, BrokenLegacyPrefsDoNotPartiallyApply) {
  MockFS fs;
  fs.files["/prefs.json"] = "{repeat:{f_data:0,f_1b";
  FilterPrefs p;
  p.begin(&fs);
  EXPECT_EQ(p.filter_data, 1);
}

// RequestFlow::expire frees idle state without changing what is forwarded.

TEST(RequestFlowExpire, FreesIdleFlowsAfterADay) {
  RequestFlow f;
  FlowSettings c;
  const uint32_t t = 1000, day = 24u * 3600 * 1000;
  for (uint8_t i = 0; i < 3; ++i) { Request p; p.payload[1] = i; EXPECT_TRUE(f.allow(&p, c, t)); }
  EXPECT_EQ(f.flowsInUse(), 3u);
  f.expire(t + day - 1);
  EXPECT_EQ(f.flowsInUse(), 3u);
  f.expire(t + day);
  EXPECT_EQ(f.flowsInUse(), 0u);
  f.expire(t + 2 * day);   // empty table is a no-op
  EXPECT_EQ(f.flowsInUse(), 0u);
}

TEST(RequestFlowExpire, KeepsFlowsThatStillOweDebtAcrossRollover) {
  const uint32_t hour = 3600u * 1000;
  for (uint32_t t : {uint32_t(5000), UINT32_MAX - 10 * hour}) {   // second base wraps during the test
    RequestFlow f;
    FlowSettings c;
    c.reqBurst = 50;
    c.reqSeconds = 3600;
    Request p;
    unsigned first = 0;
    while (f.allow(&p, c, t)) ++first;
    EXPECT_EQ(first, 50u);          // debt is now 50 hours
    f.expire(t + 25 * hour);        // idle for over a day, but still in debt
    EXPECT_EQ(f.flowsInUse(), 1u);
    unsigned second = 0;
    while (f.allow(&p, c, t + 25 * hour)) ++second;
    EXPECT_EQ(second, 25u);         // the schedule survived: 24 hours of burst are left
    f.expire(t + 80 * hour);        // debt paid off long ago
    EXPECT_EQ(f.flowsInUse(), 0u);
  }
}

TEST(RequestFlowExpire, GapLeftByExpiryDoesNotDuplicateALiveFlow) {
  RequestFlow f;
  FlowSettings c;
  c.reqBurst = 1;
  const uint32_t hour = 3600u * 1000;
  Request a, b;
  a.payload[1] = 1;
  b.payload[1] = 2;
  EXPECT_TRUE(f.allow(&a, c, 0));
  EXPECT_TRUE(f.allow(&b, c, 23 * hour));
  f.expire(25 * hour);            // frees a, keeps b
  EXPECT_EQ(f.flowsInUse(), 1u);
  EXPECT_TRUE(f.allow(&b, c, 25 * hour));
  EXPECT_FALSE(f.allow(&b, c, 25 * hour + 1));   // b is still one flow, not a new one per request
  EXPECT_EQ(f.flowsInUse(), 1u);
}

TEST(RequestFlowExpire, FreesLoginSweepRowsWhenTheLongestWindowHasPassed) {
  const uint32_t minute = 60u * 1000;
  for (uint32_t t : {uint32_t(100), UINT32_MAX - 500 * minute}) {
    RequestFlow f;
    FlowSettings c;
    c.anonBurst = 255;
    c.sweepMinutes = 1440;
    Login a(1, 1), b(2, 2);
    EXPECT_TRUE(f.allow(&a, c, t));
    EXPECT_TRUE(f.allow(&b, c, t + 10 * minute));
    EXPECT_EQ(f.sweepRowsInUse(), 2u);
    f.expire(t + 1439 * minute);
    EXPECT_EQ(f.sweepRowsInUse(), 2u);
    f.expire(t + 1440 * minute);
    EXPECT_EQ(f.sweepRowsInUse(), 1u);
    f.expire(t + 1450 * minute);
    EXPECT_EQ(f.sweepRowsInUse(), 0u);
  }
}

TEST(RequestFlowExpire, SweepLimitStillAppliesAfterExpire) {
  RequestFlow f;
  FlowSettings c;
  c.anonBurst = 255;
  c.sweepTargets = 2;
  Login a(1, 1), b(2, 1), d(3, 1);
  EXPECT_TRUE(f.allow(&a, c, 0));
  EXPECT_TRUE(f.allow(&b, c, 1));
  f.expire(2);                    // nothing is old enough
  EXPECT_FALSE(f.allow(&d, c, 3));
}
