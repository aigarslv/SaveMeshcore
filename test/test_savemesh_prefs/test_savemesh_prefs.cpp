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
  EXPECT_EQ(sidecar(fs), "{f_1byte:1,f_data:1,f_public:0,f_ver:2,f_adv:40}");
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
  EXPECT_EQ(sidecar(fs), "{f_1byte:0,f_data:0,f_public:1,f_ver:2,f_adv:40}");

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
  EXPECT_EQ(sidecar(fs), "{f_1byte:1,f_data:0,f_public:1,f_ver:2,f_adv:40}");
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

// Mirrors the MyMesh boot sequence: FilterPrefs::begin, then the node-prefs step.
static uint8_t bootAdvert(MockFS& fs, FilterPrefs& p, uint8_t& flood_max_advert, bool* saved = nullptr) {
  p.begin(&fs);
  if (p.floodMaxAdvertPending()) {
    flood_max_advert = FilterPrefs::migrateFloodMaxAdvert(flood_max_advert);
    if (saved) *saved = true;   // node prefs save
    p.finishFloodMaxAdvert(&fs);
  }
  return flood_max_advert;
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
  EXPECT_EQ(sidecar(fs), "{f_1byte:1,f_data:1,f_public:0,f_ver:3,f_adv:40}");
}

TEST(FloodMaxAdvert, ExistingV2With8BecomesThree) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:0,f_data:1,f_public:0,f_ver:2}";
  FilterPrefs p;
  uint8_t v = 8;
  EXPECT_EQ(bootAdvert(fs, p, v), 3);
  EXPECT_EQ(p.version, 3);
  EXPECT_EQ(p.filter_1byte, 0);   // v2 step does not run again
  EXPECT_EQ(sidecar(fs), "{f_1byte:0,f_data:1,f_public:0,f_ver:3,f_adv:40}");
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
  ASSERT_TRUE(p.floodMaxAdvertPending());   // node save failed: finishFloodMaxAdvert not called
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_TRUE(q.floodMaxAdvertPending());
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
  for (auto s : {"0","23","255","-1","off","24h","65536","24 1"})
    EXPECT_FALSE(savemesh::AdvertBloom::parseHours(s, &h));
  for (auto s : {"24","40","254","48 "})
    EXPECT_TRUE(savemesh::AdvertBloom::parseHours(s, &h));
}

TEST(AdvertBloom, BoundariesAndIdentity) {
  const uint32_t H = 3600000;
  uint8_t a[32]{}, b[32]{}, local[32]{};
  b[31] = 1;
  for (unsigned h : {24u,40u,254u}) {
    savemesh::AdvertBloom f;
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
  EXPECT_TRUE(f.admit(a, local, 40, start));
  EXPECT_FALSE(f.admit(a, local, 24, start + 23*H));
  EXPECT_FALSE(f.admit(a, local, 40, start + 25*H));
  EXPECT_TRUE(f.admit(a, local, 24, start + 25*H));
}
