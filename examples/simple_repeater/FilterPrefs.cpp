#include <stdio.h>
#include "FilterPrefs.h"

namespace {

// Reads the filter keys that earlier SaveMeshcore builds stored inside
// /prefs.json (repeat.f_1byte, repeat.f_data). Every other key is ignored.
class LegacyRepeatPrefs : public ConfigSerializer {
  FilterPrefs* _dest;
protected:
  void structure() override {
    def("f_1byte", _dest->filter_1byte);
    def("f_data", _dest->filter_data);
  }
public:
  LegacyRepeatPrefs(FilterPrefs* dest) : _dest(dest) { }
};

class LegacyNodePrefs : public ConfigSerializer {
  LegacyRepeatPrefs _repeat;
protected:
  void structure() override {
    def("repeat", _repeat);
  }
public:
  LegacyNodePrefs(FilterPrefs* dest) : _repeat(dest) { }
};

}

bool FilterPrefs::loadFile(FILESYSTEM* fs, const char* filename, ConfigSerializer& target) {
  if (!fs->exists(filename)) return false;
#if defined(RP2040_PLATFORM)
  auto file = fs->open(filename, "r");
#else
  auto file = fs->open(filename);
#endif
  if (!file) return false;
  bool ok = target.loadSerial(file);
  file.close();
  return ok;
}

void FilterPrefs::sanitise() {
  flow.enabled = !!flow.enabled;
  flow.automatic = !!flow.automatic;
  if (!flow.reqSeconds || flow.reqSeconds > 3600) flow.reqSeconds = 60;
  if (!flow.anonSeconds || flow.anonSeconds > 3600) flow.anonSeconds = 150;
  if (advert_hours < 24 || advert_hours > 254)
    advert_hours = savemesh::AdvertBloom::DefaultHours;
  filter_1byte = filter_1byte ? 1 : 0;
  filter_data = filter_data ? 1 : 0;
  filter_public = filter_public ? 1 : 0;
}

void FilterPrefs::begin(FILESYSTEM* fs) {
  if (loadFile(fs, FILTER_PREFS_FILE, *this)) {
    sanitise();
    if (version < 2) {
      filter_1byte = 1;
      version = 2;
      save(fs);
    }
    return;
  }

  // First boot with this build: keep any choice saved by an older build.
  // Keys missing from /prefs.json keep the defaults declared in the header.
  LegacyNodePrefs legacy(this);
  loadFile(fs, "/prefs.json", legacy);
  sanitise();
  filter_1byte = 1;   // forced on once after an update; 'filter 1byte off' persists from now on
  version = 2;   // MyMesh completes the version 3 step after the node prefs are saved
  save(fs);
}

bool FilterPrefs::save(FILESYSTEM* fs) {
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  fs->remove(FILTER_PREFS_FILE);
  auto file = fs->open(FILTER_PREFS_FILE, FILE_O_WRITE);
#elif defined(RP2040_PLATFORM)
  auto file = fs->open(FILTER_PREFS_FILE, "w");
#else
  auto file = fs->open(FILTER_PREFS_FILE, "w", true);
#endif
  if (!file) return false;
  bool ok = saveSerial(file);
  file.close();
  return ok;
}


bool FilterPrefs::flowCommand(FILESYSTEM* fs, savemesh::RequestFlow& table,
                              const char* command, char* reply) {
  const char* arg;
  using savemesh::matchCommand;
  const bool automatic = matchCommand(command, "filter autoflow", &arg);
  if (!automatic && !matchCommand(command, "filter flow", &arg)) return false;

  if (!*arg) {
    if (automatic) sprintf(reply, "> autoflow %s", flow.automatic ? "on" : "off");
    else sprintf(reply, "> flow %s, autoflow %s, req %u/%u, anon %u/%u",
                 flow.enabled ? "on" : "off", flow.automatic ? "on" : "off",
                 (unsigned)flow.reqBurst, (unsigned)flow.reqSeconds,
                 (unsigned)flow.anonBurst, (unsigned)flow.anonSeconds);
    return true;
  }
  const savemesh::FlowSettings saved = flow;
  const char* params;
  const bool anon = !automatic && matchCommand(arg, "anon", &params);
  if (anon || (!automatic && matchCommand(arg, "req", &params))) {
    if (!*params) {
      sprintf(reply, "> %s %u %u", anon ? "anon" : "req",
              (unsigned)(anon ? flow.anonBurst : flow.reqBurst),
              (unsigned)(anon ? flow.anonSeconds : flow.reqSeconds));
      return true;
    }
    if (!flow.setRate(anon, params)) {
      strcpy(reply, "Error - burst 0-255 and seconds 1-3600");
      return true;
    }
  } else if (!savemesh::parseOnOff(arg, automatic ? &flow.automatic : &flow.enabled)) {
    strcpy(reply, "Error - use on or off");
    return true;
  }

  if (saved.enabled != flow.enabled || saved.automatic != flow.automatic ||
      saved.reqBurst != flow.reqBurst || saved.reqSeconds != flow.reqSeconds ||
      saved.anonBurst != flow.anonBurst || saved.anonSeconds != flow.anonSeconds) {
    if (!save(fs)) {
      flow = saved;
      strcpy(reply, "Error - could not save filter settings");
      return true;
    }
    table.clear();
  }
  strcpy(reply, "OK");
  return true;
}
