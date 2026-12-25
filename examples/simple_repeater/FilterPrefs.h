#pragma once

// SaveMeshcore repeater filter settings.
//
// Stored in their own file instead of /prefs.json, so official MeshCore
// firmware never rewrites or drops them. Switching to stock firmware and back
// therefore keeps the operator's filter choices.

#include <Arduino.h>
#include "AdvertBloom.h"
#include "RequestFlow.h"
#include <helpers/IdentityStore.h>   // FILESYSTEM
#include <helpers/ConfigSerializer.h>

#define FILTER_PREFS_FILE  "/savemesh_prefs"
#define FILTER_PREFS_BACKUP "/savemesh_prefs.bak"  // committed settings during a non-overwriting rename
#define FILTER_PREFS_TMP   "/savemesh_prefs.tmp"   // new content is written here, then renamed over the main file

// Each one-time step compares the saved f_ver against its own FIXED version
// number, never against FILTER_PREFS_VERSION, so raising the latest version
// does not re-run older steps and reset operator choices. To force a new
// default once: bump FILTER_PREFS_VERSION and add a new step with its own
// fixed number.
//
// Version 2: filter_1byte is forced on once (fixed 2 in begin()).
// Version 3: flood.max.advert is capped at FLOOD_MAX_ADVERT_DEFAULT once
// (lower-only). It needs the node prefs, so begin() only migrates up to
// version 2 and MyMesh finishes the step to version 3.
// Version 4: CustomSTM32WLxWrapper builds enable the now-functional saved
// radio.rxgain setting once, preserving the hardware-boosted legacy behavior.
#define FILTER_PREFS_VERSION  4
#define FILTER_PREFS_V_FLOOD_MAX_ADVERT  3
#define FILTER_PREFS_V_STM32WL_RX_GAIN  4
#define FLOOD_MAX_ADVERT_DEFAULT  3

class FilterPrefs : public ConfigSerializer {
public:
  uint8_t filter_1byte = 1;   // drop multi-hop flood packets with 1-byte path hashes
  uint8_t filter_data = 1;    // drop payload types 0x06, 0x0C-0x0E, 0x0F
  uint8_t filter_public = 0;  // drop group messages on the default Public channel
  uint8_t filter_led = 0;     // 0 = off, 1 = on (stock behavior); default off to save battery
  uint8_t advert_hours = savemesh::AdvertBloom::DefaultHours;
  savemesh::FlowSettings flow;
  // "10/60m" or "off"; out needs 16 bytes.
  void formatSweep(char* out, size_t size) const;
  bool flowCommand(FILESYSTEM* fs, savemesh::RequestFlow& table, const char* command, char* reply);
  uint8_t version = 0;        // saved as f_ver, not visible in the CLI; missing = 0

  // Automatic migration waits for a successful read. An explicit change can
  // replace a malformed record, but never a file we could not open.
  bool readFailed = false;

  // Prefer a complete main record, then a committed backup, then an orphan tmp.
  void begin(FILESYSTEM* fs);

  // Verify new content before replacing the last committed settings.
  bool save(FILESYSTEM* fs);

  // An unreadable record is not a request to repeat migration on every boot.
  bool floodMaxAdvertPending() const { return !readFailed && stepPending(version, FILTER_PREFS_V_FLOOD_MAX_ADVERT); }
  bool stm32wlRxGainPending() const { return !readFailed && stepPending(version, FILTER_PREFS_V_STM32WL_RX_GAIN); }

  // A one-time step introduced at step_version still has to run.
  static bool stepPending(uint8_t saved_version, uint8_t step_version) { return saved_version < step_version; }

  // Lower-only: values above the default become the default, 0..default are kept.
  static uint8_t migrateFloodMaxAdvert(uint8_t current) {
    return current > FLOOD_MAX_ADVERT_DEFAULT ? FLOOD_MAX_ADVERT_DEFAULT : current;
  }

  // Retrying the filter version marker must not rewrite unchanged node prefs.
  // If a changed cap cannot be saved, keep the step pending for the next boot.
  template<class SaveNodePrefs>
  void applyFloodMaxAdvert(FILESYSTEM* fs, uint8_t& cap, SaveNodePrefs saveNodePrefs) {
    if (!floodMaxAdvertPending()) return;
    const uint8_t previous = cap;
    cap = migrateFloodMaxAdvert(previous);
    if (cap == previous || saveNodePrefs()) finishFloodMaxAdvert(fs);
  }

  // Record completion only when the stored node cap already matches.
  bool finishFloodMaxAdvert(FILESYSTEM* fs) {
    if (readFailed) return false;   // do not overwrite an unreadable file; the step stays pending
    if (version < FILTER_PREFS_V_FLOOD_MAX_ADVERT) version = FILTER_PREFS_V_FLOOD_MAX_ADVERT;   // never lowers a newer version
    return save(fs);
  }

  // STM32WL wrappers previously ignored saved rxgain=0 while hardware boost
  // remained enabled. Enable it once before the functional setter can apply it.
  template<class SaveNodePrefs>
  void applySTM32WLRxGain(FILESYSTEM* fs, uint8_t& gain, SaveNodePrefs saveNodePrefs) {
    if (!stm32wlRxGainPending()) return;
    const uint8_t previous = gain;
    gain = 1;
    if (gain == previous || saveNodePrefs()) finishSTM32WLRxGain(fs);
  }

  bool finishSTM32WLRxGain(FILESYSTEM* fs) {
    if (readFailed) return false;
    if (version < FILTER_PREFS_V_STM32WL_RX_GAIN) version = FILTER_PREFS_V_STM32WL_RX_GAIN;
    return save(fs);
  }

protected:
  void structure() override {
    def("f_1byte", filter_1byte);
    def("f_data", filter_data);
    def("f_public", filter_public);
    def("f_ver", version);
    def("f_adv", advert_hours);
    def("fl_on", flow.enabled);
    def("fl_auto", flow.automatic);
    def("fl_rb", flow.reqBurst);
    def("fl_rs", flow.reqSeconds);
    def("fl_ab", flow.anonBurst);
    def("fl_as", flow.anonSeconds);
    def("fl_st", flow.sweepTargets);
    def("fl_sm", flow.sweepMinutes);
    def("f_led", filter_led);   // appended last; a file without it means off
  }

private:
  bool blocked = false;  // failed open or pending recovery of the only good copy
  bool loadFile(FILESYSTEM* fs, const char* filename, ConfigSerializer& target);
  bool loadComplete(FILESYSTEM* fs, const char* filename);   // non-empty and parses
  bool sameValues(const FilterPrefs& other) const;
  void assignValues(const FilterPrefs& other);
  static bool isEmptyFile(FILESYSTEM* fs, const char* filename);
  static bool replaceMain(FILESYSTEM* fs);
  void sanitise();
};
