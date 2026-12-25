#pragma once

#include <Arduino.h>
#include <helpers/IdentityStore.h>   // FILE_O_WRITE
#include <helpers/ConfigSerializer.h>

// SaveMeshcore: power-safe storage for /prefs.json.
//
// A save writes and verifies a new copy first and then renames it over the old file, so losing
// power at any moment leaves either the old settings or the new ones. LittleFS replaces the file
// in one step. SPIFFS (ESP32) refuses to rename over an existing file, so there the old file is
// moved to the backup name first, and load() brings it back if the save did not finish.
// MeshCore PR #3763 covers the same problem for more files. See docs/upstream-patches.md

#define NODE_PREFS_FILE    "/prefs.json"
#define NODE_PREFS_TMP     "/prefs.json.tmp"
#define NODE_PREFS_BACKUP  "/prefs.json.bak"

namespace node_prefs_file {

enum class LoadResult : uint8_t {
  MISSING,      // no saved settings, or an empty file
  LOADED,
  DAMAGED,      // opened but incomplete: part of the settings may have been read
  UNREADABLE    // could not be opened, or restored from its backup: good settings may still be stored
};

// RP2040 always wants an open mode; the other platforms read by default.
#if defined(RP2040_PLATFORM)
template<class FS>
auto openRead(FS* fs, const char* path) -> decltype(fs->open(path, "r")) {
  return fs->open(path, "r");
}
#else
template<class FS>
auto openRead(FS* fs, const char* path) -> decltype(fs->open(path)) {
  return fs->open(path);
}
#endif

template<class FS>
auto openWrite(FS* fs, const char* path) -> decltype(openRead(fs, path)) {
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  return fs->open(path, FILE_O_WRITE);
#elif defined(RP2040_PLATFORM)
  return fs->open(path, "w");
#else
  return fs->open(path, "w", true);
#endif
}

// Compares what is printed to it with a stored file. This verifies every setting without a second
// copy of the settings in RAM.
class CompareStream : public Stream {
  Stream& _stored;
  bool _same = true;

public:
  explicit CompareStream(Stream& stored) : _stored(stored) { }

  using Print::write;
  size_t write(uint8_t b) override {
    if (_same && _stored.read() != b) _same = false;
    return _same ? 1 : 0;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() { }

  bool matches() { return _same && _stored.available() <= 0; }
};

template<class FS>
LoadResult readFile(FS* fs, const char* path, ConfigSerializer& prefs) {
  if (!fs->exists(path)) return LoadResult::MISSING;
  auto file = openRead(fs, path);
  if (!file) return LoadResult::UNREADABLE;
  LoadResult result = LoadResult::MISSING;
  if (file.available() > 0) result = prefs.loadSerial(file) ? LoadResult::LOADED : LoadResult::DAMAGED;
  file.close();
  return result;
}

// Parses a file without applying any setting.
class SyntaxCheck : public ConfigSerializer {
protected:
  void structure() override { }
};

// Replaces the main file with its backup. The backup is only gone when this succeeds.
template<class FS>
bool restoreBackup(FS* fs) {
  if (fs->rename(NODE_PREFS_BACKUP, NODE_PREFS_FILE)) return true;
  return fs->exists(NODE_PREFS_FILE) && fs->remove(NODE_PREFS_FILE)
      && fs->rename(NODE_PREFS_BACKUP, NODE_PREFS_FILE);
}

template<class FS>
LoadResult load(FS* fs, ConfigSerializer& prefs) {
  if (fs->exists(NODE_PREFS_BACKUP)) {
    // Choose the file before applying it, so a damaged one leaves nothing behind in 'prefs'.
    SyntaxCheck check;
    LoadResult main = readFile(fs, NODE_PREFS_FILE, check);
    if (main == LoadResult::UNREADABLE) return main;   // change nothing, the next boot tries again
    if (main != LoadResult::LOADED) {
      LoadResult backup = readFile(fs, NODE_PREFS_BACKUP, check);
      if (backup == LoadResult::UNREADABLE) return backup;
      if (backup == LoadResult::LOADED && !restoreBackup(fs)) {
        readFile(fs, NODE_PREFS_BACKUP, prefs);
        return LoadResult::UNREADABLE;   // run on the backup, but save nothing that could replace it
      }
    }
  }

  LoadResult result = readFile(fs, NODE_PREFS_FILE, prefs);
  if (result == LoadResult::UNREADABLE) return result;
  // An unfinished save is never used: the settings it would have replaced are still there.
  if (fs->exists(NODE_PREFS_TMP)) fs->remove(NODE_PREFS_TMP);
  if (result == LoadResult::LOADED && fs->exists(NODE_PREFS_FILE) && fs->exists(NODE_PREFS_BACKUP)) {
    fs->remove(NODE_PREFS_BACKUP);
  }
  return result;
}

template<class FS>
bool replaceFile(FS* fs) {
  if (fs->rename(NODE_PREFS_TMP, NODE_PREFS_FILE)) return true;
  if (!fs->exists(NODE_PREFS_FILE)) return false;
  if (!fs->rename(NODE_PREFS_FILE, NODE_PREFS_BACKUP)) return false;
  if (!fs->rename(NODE_PREFS_TMP, NODE_PREFS_FILE)) {
    fs->rename(NODE_PREFS_BACKUP, NODE_PREFS_FILE);
    return false;
  }
  fs->remove(NODE_PREFS_BACKUP);
  return true;
}

// Returns false, and leaves the stored settings alone, when the new ones cannot be stored.
template<class FS>
bool save(FS* fs, ConfigSerializer& prefs) {
  // A leftover backup is stale next to the main file, and the only good copy without it.
  if (fs->exists(NODE_PREFS_BACKUP)) {
    bool ready = fs->exists(NODE_PREFS_FILE) ? fs->remove(NODE_PREFS_BACKUP)
                                             : fs->rename(NODE_PREFS_BACKUP, NODE_PREFS_FILE);
    if (!ready) return false;
  }
  if (fs->exists(NODE_PREFS_TMP) && !fs->remove(NODE_PREFS_TMP)) return false;

  // Do not wear the flash with settings that are stored already. A damaged file never matches, and
  // one that cannot be opened now is replaced as usual: load() has read all of it.
  {
    auto file = openRead(fs, NODE_PREFS_FILE);
    if (file) {
      CompareStream check(file);
      const bool unchanged = prefs.saveSerial(check) && check.matches();
      file.close();
      if (unchanged) return true;
    }
  }

  bool ok = false;
  {
    auto file = openWrite(fs, NODE_PREFS_TMP);
    if (!file) return false;
    ok = prefs.saveSerial(file);
    file.close();
  }
  if (ok) {
    auto file = openRead(fs, NODE_PREFS_TMP);
    ok = false;
    if (file) {
      CompareStream check(file);
      ok = prefs.saveSerial(check) && check.matches();
      file.close();
    }
  }
  if (ok && replaceFile(fs)) return true;
  fs->remove(NODE_PREFS_TMP);
  return false;
}

}
