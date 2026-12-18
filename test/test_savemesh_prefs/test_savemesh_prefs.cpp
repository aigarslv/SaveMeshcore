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
  EXPECT_EQ(sidecar(fs), "{f_1byte:1,f_data:1,f_public:0,f_ver:2,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150}");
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
  EXPECT_EQ(sidecar(fs), "{f_1byte:0,f_data:0,f_public:1,f_ver:2,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150}");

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
  EXPECT_EQ(sidecar(fs), "{f_1byte:1,f_data:0,f_public:1,f_ver:2,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150}");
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
  EXPECT_EQ(sidecar(fs), "{f_1byte:1,f_data:1,f_public:0,f_ver:3,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150}");
}

TEST(FloodMaxAdvert, ExistingV2With8BecomesThree) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = "{f_1byte:0,f_data:1,f_public:0,f_ver:2}";
  FilterPrefs p;
  uint8_t v = 8;
  EXPECT_EQ(bootAdvert(fs, p, v), 3);
  EXPECT_EQ(p.version, 3);
  EXPECT_EQ(p.filter_1byte, 0);   // v2 step does not run again
  EXPECT_EQ(sidecar(fs), "{f_1byte:0,f_data:1,f_public:0,f_ver:3,f_adv:40,fl_on:1,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150}");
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
  EXPECT_TRUE(FilterPrefs::stepPending(3, 4));
  EXPECT_FALSE(FilterPrefs::stepPending(4, 4));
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
  ASSERT_TRUE(f.allocate());   // idempotent, keeps history
  EXPECT_TRUE(f.admit(a, local, 40, 10));
  EXPECT_FALSE(f.admit(a, local, 40, 11));
  f.release();
  EXPECT_FALSE(f.active());
  EXPECT_TRUE(f.admit(a, local, 40, 12));
  f.release();   // safe twice
  ASSERT_TRUE(f.allocate());
  EXPECT_TRUE(f.admit(a, local, 40, 13));   // history is empty again
}

TEST(AdvertBloom, SettingWhileUnallocatedIsPending) {
  // Mirrors MyMesh: a non-zero saved value needs the table, or it takes effect after reboot.
  savemesh::AdvertBloom f;
  uint8_t hours = 40;
  EXPECT_TRUE(hours != 0 && !f.active());   // pending reboot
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
  EXPECT_STREQ(out,"> flow on, autoflow on, req 3/60, anon 4/150");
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
  EXPECT_EQ(sizeof(f),24u*RequestFlow::Slots);
  for(unsigned i=0;i<=RequestFlow::Slots;i++) {
    p.payload[0]=i;
    EXPECT_TRUE(f.allow(&p,c,i));
  }
  p.payload[0]=1;
  EXPECT_FALSE(f.allow(&p,c,500));
  p.payload[0]=0;
  EXPECT_TRUE(f.allow(&p,c,501));
}

// Transactional save: a failed or interrupted save must never lose the
// previous settings on disk.

static const char* kTmp = FILTER_PREFS_TMP;

static const char* kUserFile =
    "{f_1byte:1,f_data:1,f_public:1,f_ver:3,f_adv:72,fl_on:0,fl_auto:1,fl_rb:3,fl_rs:60,fl_ab:4,fl_as:150}";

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

TEST(TransactionalSave, RenameFailureNeverLosesSettings) {
  // Every rename fails, so the fallback removes the main file and cannot
  // restore it. The complete tmp file survives and the next boot recovers it:
  // settings are never reset, though save() reported an error.
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = kUserFile;
  FilterPrefs p;
  p.begin(&fs);
  p.flow.enabled = 1;
  fs.fail_rename = true;
  EXPECT_FALSE(p.save(&fs));
  fs.fail_rename = false;
  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.flow.enabled, 1);
  EXPECT_EQ(q.filter_public, 1);
  EXPECT_EQ(q.advert_hours, 72);
  EXPECT_EQ(q.version, 3);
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

TEST(TransactionalSave, RenameThatCannotOverwriteFallsBackToRemove) {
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

TEST(TransactionalSave, PowerLossBetweenRemoveAndRenameRecoversFromTmp) {
  MockFS fs;
  fs.files[FILTER_PREFS_FILE] = kUserFile;
  fs.rename_fails_on_existing = true;
  fs.crash_after_remove = FILTER_PREFS_FILE;
  FilterPrefs p;
  p.begin(&fs);
  p.flow.enabled = 1;
  p.advert_hours = 48;
  EXPECT_FALSE(p.save(&fs));
  ASSERT_TRUE(fs.dead);
  fs.dead = false;   // power returns
  fs.crash_after_remove.clear();
  EXPECT_FALSE(fs.exists(FILTER_PREFS_FILE));
  ASSERT_TRUE(fs.exists(kTmp));

  FilterPrefs q;
  q.begin(&fs);
  EXPECT_EQ(q.flow.enabled, 1);
  EXPECT_EQ(q.advert_hours, 48);
  EXPECT_EQ(q.filter_public, 1);
  EXPECT_EQ(q.version, 3);
  EXPECT_FALSE(q.floodMaxAdvertPending());
  EXPECT_TRUE(fs.exists(FILTER_PREFS_FILE));
  EXPECT_FALSE(fs.exists(kTmp));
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
