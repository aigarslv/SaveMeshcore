#include <stdio.h>
#include <initializer_list>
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
  if (!file) { blocked = true; return false; }
  bool ok = target.loadSerial(file);
  file.close();
  return ok;
}

// Like loadFile, but an empty file does not count: a truncated save leaves one.
bool FilterPrefs::loadComplete(FILESYSTEM* fs, const char* filename) {
  if (!fs->exists(filename)) return false;
#if defined(RP2040_PLATFORM)
  auto file = fs->open(filename, "r");
#else
  auto file = fs->open(filename);
#endif
  if (!file) { blocked = true; return false; }
  bool ok = file.available() > 0 && loadSerial(file);
  file.close();
  return ok;
}

bool FilterPrefs::sameValues(const FilterPrefs& o) const {
  return filter_1byte == o.filter_1byte && filter_data == o.filter_data &&
         filter_public == o.filter_public && filter_led == o.filter_led && advert_hours == o.advert_hours &&
         version == o.version && flow.enabled == o.flow.enabled &&
         flow.automatic == o.flow.automatic && flow.reqBurst == o.flow.reqBurst &&
         flow.reqSeconds == o.flow.reqSeconds && flow.anonBurst == o.flow.anonBurst &&
         flow.anonSeconds == o.flow.anonSeconds &&
         flow.sweepTargets == o.flow.sweepTargets && flow.sweepMinutes == o.flow.sweepMinutes;
}

void FilterPrefs::assignValues(const FilterPrefs& o) {
  filter_1byte = o.filter_1byte;
  filter_data = o.filter_data;
  filter_public = o.filter_public;
  filter_led = o.filter_led;
  advert_hours = o.advert_hours;
  flow = o.flow;
  version = o.version;
}

// An empty file holds no settings, so replacing it loses nothing.
bool FilterPrefs::isEmptyFile(FILESYSTEM* fs, const char* filename) {
  if (!fs->exists(filename)) return false;
#if defined(RP2040_PLATFORM)
  auto file = fs->open(filename, "r");
#else
  auto file = fs->open(filename);
#endif
  if (!file) return false;
  bool empty = file.available() <= 0;
  file.close();
  return empty;
}

// Prefer atomic replacement. Backends that refuse to overwrite must keep
// the previous settings until the new name is in place.
bool FilterPrefs::replaceMain(FILESYSTEM* fs) {
  if (fs->rename(FILTER_PREFS_TMP, FILTER_PREFS_FILE)) return true;
  if (fs->exists(FILTER_PREFS_BACKUP) || !fs->exists(FILTER_PREFS_FILE) ||
      !fs->rename(FILTER_PREFS_FILE, FILTER_PREFS_BACKUP)) return false;
  if (!fs->rename(FILTER_PREFS_TMP, FILTER_PREFS_FILE)) {
    fs->rename(FILTER_PREFS_BACKUP, FILTER_PREFS_FILE);  // boot retries if needed
    return false;
  }
  fs->remove(FILTER_PREFS_BACKUP);
  return true;
}

void FilterPrefs::sanitise() {
  flow.enabled = !!flow.enabled;
  flow.automatic = !!flow.automatic;
  if (!flow.reqSeconds || flow.reqSeconds > 3600) flow.reqSeconds = 60;
  if (!flow.anonSeconds || flow.anonSeconds > 3600) flow.anonSeconds = 150;
  if (flow.sweepTargets > 16) flow.sweepTargets = 10;
  if (!flow.sweepMinutes || flow.sweepMinutes > 1440) flow.sweepMinutes = 60;
  if (advert_hours != 0 && (advert_hours < 23 || advert_hours > 254))
    advert_hours = savemesh::AdvertBloom::DefaultHours;
  filter_1byte = filter_1byte ? 1 : 0;
  filter_data = filter_data ? 1 : 0;
  filter_public = filter_public ? 1 : 0;
  if (filter_led > 1) filter_led = 0;   // unknown value: stay dark
}

void FilterPrefs::begin(FILESYSTEM* fs) {
  readFailed = blocked = false;
  FilterPrefs candidate;
  bool loaded = candidate.loadComplete(fs, FILTER_PREFS_FILE);
  if (candidate.blocked) { readFailed = blocked = true; return; }
  if (loaded) {
    if (fs->exists(FILTER_PREFS_TMP)) fs->remove(FILTER_PREFS_TMP);
    if (fs->exists(FILTER_PREFS_BACKUP)) fs->remove(FILTER_PREFS_BACKUP);
  } else {
    // Each attempt parses into fresh defaults. A file that cannot be
    // opened might still contain valid settings. Leave it for the next boot.
    for (const char* path : {FILTER_PREFS_BACKUP, FILTER_PREFS_TMP}) {
      if (!fs->exists(path)) continue;
      FilterPrefs recovered;
      if (!recovered.loadComplete(fs, path)) {
        if (recovered.blocked) { readFailed = blocked = true; return; }
        fs->remove(path);   // opened and parsed as incomplete
        continue;
      }
      candidate.assignValues(recovered);
      loaded = true;
      // The main file is missing or malformed. Keep the recovered copy
      // intact and prevent later saves if promotion cannot finish.
      if (fs->exists(FILTER_PREFS_FILE)) fs->remove(FILTER_PREFS_FILE);
      if (!fs->rename(path, FILTER_PREFS_FILE)) {
        assignValues(candidate);
        sanitise();
        readFailed = blocked = true;
        return;
      }
      if (fs->exists(FILTER_PREFS_TMP)) fs->remove(FILTER_PREFS_TMP);
      break;
    }
  }

  if (loaded) {
    assignValues(candidate);
    sanitise();
    if (version < 2) {
      filter_1byte = 1;
      version = 2;
      save(fs);
    }
    return;
  }

  // The main file holds data but could not be read, and nothing recovered it.
  readFailed = fs->exists(FILTER_PREFS_FILE) && !isEmptyFile(fs, FILTER_PREFS_FILE);

  // First boot with this build: keep any choice saved by an older build.
  // Keys missing from /prefs.json keep the defaults declared in the header.
  FilterPrefs legacy_values;
  LegacyNodePrefs legacy(&legacy_values);
  if (loadFile(fs, "/prefs.json", legacy)) {
    filter_1byte = legacy_values.filter_1byte;
    filter_data = legacy_values.filter_data;
  }
  if (blocked) { readFailed = true; return; }
  sanitise();
  filter_1byte = 1;   // forced on once after an update; 'filter 1byte off' persists from now on
  version = 2;   // MyMesh completes the version 3 step after the node prefs are saved
  if (!readFailed) save(fs);
}

bool FilterPrefs::save(FILESYSTEM* fs) {
  if (blocked || fs->exists(FILTER_PREFS_BACKUP)) return false;
  if (fs->exists(FILTER_PREFS_TMP) && !fs->remove(FILTER_PREFS_TMP)) return false;
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  auto file = fs->open(FILTER_PREFS_TMP, FILE_O_WRITE);
#elif defined(RP2040_PLATFORM)
  auto file = fs->open(FILTER_PREFS_TMP, "w");
#else
  auto file = fs->open(FILTER_PREFS_TMP, "w", true);
#endif
  if (!file) return false;
  bool ok = saveSerial(file);
  file.close();

  // The tmp file must read back complete and equal before it replaces anything.
  FilterPrefs check;
  if (!ok || !check.loadComplete(fs, FILTER_PREFS_TMP) || !sameValues(check)) {
    fs->remove(FILTER_PREFS_TMP);
    return false;
  }
  if (!replaceMain(fs)) {
    fs->remove(FILTER_PREFS_TMP);   // never promote a rejected change on reboot
    return false;
  }
  readFailed = false;
  return true;
}


void FilterPrefs::formatSweep(char* out, size_t size) const {
  if (!flow.sweepTargets) snprintf(out, size, "off");
  else snprintf(out, size, "%u/%um", (unsigned)flow.sweepTargets, (unsigned)flow.sweepMinutes);
}

bool FilterPrefs::flowCommand(FILESYSTEM* fs, savemesh::RequestFlow& table,
                              const char* command, char* reply) {
  const char* arg;
  using savemesh::matchCommand;
  const bool automatic = matchCommand(command, "filter autoflow", &arg);
  if (!automatic && !matchCommand(command, "filter flow", &arg)) return false;

  if (!*arg) {
    if (automatic) sprintf(reply, "> autoflow %s", flow.automatic ? "on" : "off");
    else {
      char sweep[16];
      formatSweep(sweep, sizeof(sweep));
      sprintf(reply, "> flow %s, autoflow %s, req %u/%u, anon %u/%u, sweep %s",
              flow.enabled ? "on" : "off", flow.automatic ? "on" : "off",
              (unsigned)flow.reqBurst, (unsigned)flow.reqSeconds,
              (unsigned)flow.anonBurst, (unsigned)flow.anonSeconds, sweep);
    }
    return true;
  }
  const savemesh::FlowSettings saved = flow;
  const char* params;
  const bool anon = !automatic && matchCommand(arg, "anon", &params);
  if (!automatic && matchCommand(arg, "sweep", &params)) {
    if (!*params) {
      char sweep[16];
      formatSweep(sweep, sizeof(sweep));
      sprintf(reply, "> sweep %s", sweep);
      return true;
    }
    if (!flow.setSweep(params)) {
      strcpy(reply, "Error - targets 0-16 and minutes 1-1440, or off");
      return true;
    }
  } else if (anon || (!automatic && matchCommand(arg, "req", &params))) {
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
      saved.anonBurst != flow.anonBurst || saved.anonSeconds != flow.anonSeconds ||
      saved.sweepTargets != flow.sweepTargets || saved.sweepMinutes != flow.sweepMinutes) {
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
