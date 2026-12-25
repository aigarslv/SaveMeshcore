#pragma once

// In-memory filesystem for the SaveMeshcore preference tests. Only the
// native_savemesh_prefs environment puts this directory on its include path,
// so it replaces helpers/IdentityStore.h (and its FILESYSTEM type) for that
// build alone.

#include <Arduino.h>
#include <map>
#include <string>

struct MockFile : public Stream {
  std::string* data = nullptr;
  size_t pos = 0;
  bool* fail_writes = nullptr;
  int* write_budget = nullptr;   // bytes still accepted; negative means unlimited
  int* steps_until_crash = nullptr;
  bool* dead = nullptr;

  explicit operator bool() const { return data != nullptr; }
  int available() override { return data ? (int)(data->size() - pos) : 0; }
  int read() override { return (data && pos < data->size()) ? (unsigned char)(*data)[pos++] : -1; }
  int read(void* out, size_t len) {
    size_t n = data ? data->copy((char*)out, len, pos) : 0;
    pos += n;
    return (int)n;
  }
  int peek() override { return (data && pos < data->size()) ? (unsigned char)(*data)[pos] : -1; }
  using Print::write;
  size_t write(uint8_t b) override {
    if (!data || (fail_writes && *fail_writes)) return 0;
    if (dead && *dead) return 0;
    if (steps_until_crash && *steps_until_crash >= 0 && --*steps_until_crash < 0) {
      *dead = true;
      return 0;
    }
    if (write_budget && *write_budget >= 0) {
      if (*write_budget == 0) return 0;
      --*write_budget;
    }
    data->push_back((char)b);
    return 1;
  }
  void close() {}
};

struct MockFS {
  std::map<std::string, std::string> files;
  bool fail_writes = false;   // simulates a full or failing filesystem
  int write_budget = -1;      // >= 0: accept only this many more bytes, then fail (partial file)
  bool fail_open = false;     // opening a file for writing fails
  bool fail_rename = false;   // every rename fails
  bool rename_fails_on_existing = false;   // like some ESP32 backends: no overwrite
  std::string fail_read_path;
  std::string crash_after_rename_to;
  std::string crash_after_remove;   // power is lost right after this file is removed
  int steps_until_crash = -1; // >= 0: power is lost instead of the change after this many (a byte, create, remove or rename)
  bool dead = false;          // power is off: every call fails until a test clears it ("reboot")

  // False when power is off, or goes off right before this change.
  bool step() {
    if (!dead && steps_until_crash >= 0 && --steps_until_crash < 0) dead = true;
    return !dead;
  }

  bool exists(const char* name) { return !dead && files.count(name) > 0; }
  MockFile open(const char* name) {
    MockFile f;
    if (dead || fail_read_path == name) return f;
    auto it = files.find(name);
    if (it != files.end()) f.data = &it->second;
    return f;
  }
  MockFile open(const char* name, const char*, bool) {
    MockFile f;
    if (dead || fail_open || !step()) return f;
    files[name].clear();
    f.data = &files[name];
    f.fail_writes = &fail_writes;
    f.write_budget = &write_budget;
    f.steps_until_crash = &steps_until_crash;
    f.dead = &dead;
    return f;
  }
  bool remove(const char* name) {
    if (!step()) return false;
    bool had = files.erase(name) > 0;
    if (had && crash_after_remove == name) dead = true;
    return had;
  }
  // Atomic replace, as LittleFS documents it.
  bool rename(const char* from, const char* to) {
    if (dead || fail_rename || !step()) return false;
    auto it = files.find(from);
    if (it == files.end()) return false;
    if (rename_fails_on_existing && files.count(to)) return false;
    std::string content = it->second;
    files.erase(it);
    files[to] = content;
    if (crash_after_rename_to == to) dead = true;
    return true;
  }
};

#define FILESYSTEM MockFS
