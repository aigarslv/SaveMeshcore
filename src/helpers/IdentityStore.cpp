#include "IdentityStore.h"

// SaveMeshcore: an identity is written to a temp file, checked, and then renamed over the old one, so
// there is a complete identity at any moment. SPIFFS (ESP32) refuses to rename over an existing file.
// There the old file is removed first, and load() uses the temp file if the power is lost in between.

static void makePath(char* dest, const char* dir, const char* name, const char* ext) {
  sprintf(dest, "%s/%s%s", dir, name, ext);
}

static File openRead(FILESYSTEM* fs, const char* path) {
#if defined(RP2040_PLATFORM)
  return fs->open(path, "r");
#else
  return fs->open(path);
#endif
}

static File openWrite(FILESYSTEM* fs, const char* path) {
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  return fs->open(path, FILE_O_WRITE);
#elif defined(RP2040_PLATFORM)
  return fs->open(path, "w");
#else
  return fs->open(path, "w", true);
#endif
}

// Compares what is written to it with a stored file.
class IdentityCheck : public Stream {
  Stream& _stored;
public:
  explicit IdentityCheck(Stream& stored) : _stored(stored) { }
  using Print::write;
  size_t write(uint8_t b) override { return _stored.read() == b ? 1 : 0; }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() { }
};

static bool writeAll(Stream& s, const mesh::LocalIdentity& id, const uint8_t* extra, size_t extra_len) {
  return id.writeTo(s) && (extra_len == 0 || s.write(extra, extra_len) == extra_len);
}

static File openStored(FILESYSTEM* fs, const char* dir, const char* name) {
  char filename[40];
  makePath(filename, dir, name, ".id");
  if (!fs->exists(filename)) makePath(filename, dir, name, ".tmp");
  return openRead(fs, filename);
}

bool IdentityStore::write(const char* name, const mesh::LocalIdentity& id, const uint8_t* extra, size_t extra_len) {
  char filename[40], temp[40];
  makePath(filename, _dir, name, ".id");
  makePath(temp, _dir, name, ".tmp");

  if (_fs->exists(temp)) {
    // without the main file, this is the stored identity
    bool ready = _fs->exists(filename) ? _fs->remove(temp) : _fs->rename(temp, filename);
    if (!ready) return false;
  }

  bool ok = false;
  {
    File file = openWrite(_fs, temp);
    if (file) {
      ok = writeAll(file, id, extra, extra_len);
      file.close();
    }
  }
  if (ok) {
    File file = openRead(_fs, temp);
    ok = false;
    if (file) {
      IdentityCheck check(file);
      ok = writeAll(check, id, extra, extra_len);
      file.close();
    }
  }
  if (ok && _fs->rename(temp, filename)) return true;
  if (ok && (!_fs->exists(filename) || _fs->remove(filename))) {
    _fs->rename(temp, filename);   // if this fails, load() uses the temp file
    return true;
  }
  _fs->remove(temp);
  MESH_DEBUG_PRINTLN("IdentityStore::save() failed");
  return false;
}

bool IdentityStore::load(const char *name, mesh::LocalIdentity& id) {
  bool loaded = false;
  File file = openStored(_fs, _dir, name);
  if (file) {
    loaded = id.readFrom(file);
    file.close();
  }
  return loaded;
}

bool IdentityStore::load(const char *name, mesh::LocalIdentity& id, char display_name[], int max_name_sz) {
  bool loaded = false;
  File file = openStored(_fs, _dir, name);
  if (file) {
    loaded = id.readFrom(file);

    int n = max_name_sz;   // up to 32 bytes
    if (n > 32) n = 32;
    file.read((uint8_t *) display_name, n);
    display_name[n - 1] = 0;  // ensure null terminator

    file.close();
  }
  return loaded;
}

bool IdentityStore::save(const char *name, const mesh::LocalIdentity& id) {
  return write(name, id, NULL, 0);
}

bool IdentityStore::save(const char *name, const mesh::LocalIdentity& id, const char display_name[]) {
  uint8_t tmp[32];
  memset(tmp, 0, sizeof(tmp));
  int n = strlen(display_name);
  if (n > sizeof(tmp)-1) n = sizeof(tmp)-1;
  memcpy(tmp, display_name, n);
  return write(name, id, tmp, sizeof(tmp));
}
