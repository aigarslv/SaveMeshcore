#pragma once

// Runs the real CommonCLI on simulated hardware. The firmware sources are built in test_cli.cpp.

#include <gtest/gtest.h>

#include <algorithm>
#include <stdio.h>
#include <string>

#include <helpers/CommonCLI.h>
#include "target.h"

namespace cli_test {

class TestBoard : public mesh::MainBoard {
public:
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

class Node : public CommonCLICallbacks {
  TestBoard board;
  TestClock clock;
  TransportKeyStore keys;
  RegionMap regions;
  ClientACL acl;
  mesh::LocalIdentity id;

public:
  struct Sensors : public SensorManager {
    int changes = 0;
    bool setSettingValue(const char*, const char*) override { changes++; return true; }
  } sensors;
  NodePrefs prefs;
  CommonCLI cli;
  int saves = 0;
  int temp_radio_mins = 0;   // the last accepted tempradio time

  Node() : regions(keys), cli(board, clock, sensors, regions, acl, &prefs, this) { }

  std::string run(const std::string& command) {
    char line[200], reply[200] = "";
    snprintf(line, sizeof(line), "%s", command.c_str());
    cli.handleCommand(0, line, reply);
    return reply;
  }

  void savePrefs() override { saves++; }
  const char* getFirmwareVer() override { return ""; }
  const char* getBuildDate() override { return ""; }
  const char* getRole() override { return ""; }
  bool formatFileSystem() override { return false; }
  void sendSelfAdvertisement(int, bool) override { }
  void updateAdvertTimer() override { }
  void updateFloodAdvertTimer() override { }
  void setLoggingOn(bool) override { }
  void eraseLogFile() override { }
  void dumpLogFile() override { }
  void setTxPower(int8_t) override { }
  void formatNeighborsReply(char*) override { }
  void formatStatsReply(char*) override { }
  void formatRadioStatsReply(char*) override { }
  void formatPacketStatsReply(char*) override { }
  mesh::LocalIdentity& getSelfId() override { return id; }
  void saveIdentity(const mesh::LocalIdentity&) override { }
  void clearStats() override { }
  void applyTempRadioParams(float, float, uint8_t, uint8_t, int mins) override { temp_radio_mins = mins; }
};

}  // namespace cli_test
